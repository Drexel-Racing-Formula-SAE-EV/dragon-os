/* crash_log.c - see crash_log.h. Author: Mahad Faisal* (2026) */
#include "platform/log/crash_log.h"
#include "can/generated/ams_ecu_messages.h"
#include "platform/lib/crc.h"

#include <stddef.h>
#include <string.h>

#define CRASH_TIMES_MAGIC 0x48535243u
#define CRASH_LOG_RECORDS (CRASH_LOG_SIZE / (uint32_t)sizeof(crash_record_t))

static uint32_t record_crc(const void *record)
{
    return crc32_zlib(0u, record, offsetof(crash_record_t, crc));
}

static bool read_at(const crash_flash_t *flash, uint32_t index, crash_record_t *out, bool *blank)
{
    memcpy(out, flash->map(CRASH_LOG_BASE + (index * (uint32_t)sizeof(*out))), sizeof(*out));
    const uint8_t *const p = (const uint8_t *)out;
    *blank = true;
    for(size_t i = 0u; i < sizeof(*out); i++) *blank = *blank && (p[i] == 0xFFu);
    return !*blank && (out->crc == record_crc(out));
}

/* Behind the last used place, also when a power loss damaged that one. */
static uint32_t next_place(const crash_flash_t *flash, uint32_t *last_sequence)
{
    crash_record_t old;
    uint32_t next = 0u;
    bool blank = false;
    *last_sequence = 0u;
    for(uint32_t i = 0u; i < CRASH_LOG_RECORDS; i++)
    {
        if(read_at(flash, i, &old, &blank)) *last_sequence = old.sequence;
        if(!blank) next = i + 1u;
    }
    return next;
}

static bool program_at(const crash_flash_t *flash, uint32_t index, const void *record)
{
    return flash->program(CRASH_LOG_BASE + (index * (uint32_t)sizeof(crash_record_t)),
                          (const uint32_t *)record, (uint32_t)sizeof(crash_record_t) / 4u);
}

bool crash_log_append(const crash_flash_t *flash, crash_record_t *record)
{
    uint32_t last;
    if(flash == NULL) return false;
    uint32_t next = next_place(flash, &last);
    record->sequence = last + 1u;
    record->reserved = 0u;
    record->crc = record_crc(record);
    if(next >= (CRASH_LOG_RECORDS - 1u)) /* the calls must fit too */
    {
        if(!flash->erase(CRASH_LOG_BASE, CRASH_LOG_SIZE)) return false;
        next = 0u;
    }
    return program_at(flash, next, record);
}

void crash_calls_seal(crash_calls_t *calls, uint8_t board, uint32_t sequence)
{
    calls->sequence = sequence;
    calls->board = board;
    calls->kind = CRASH_CALLS;
    calls->version = 1u;
    calls->crc = record_crc(calls);
}

bool crash_calls_valid(const crash_calls_t *calls)
{
    return (calls->kind == (uint8_t)CRASH_CALLS) && (calls->count <= CRASH_CALLS_MAX) &&
           (calls->crc == record_crc(calls));
}

bool crash_calls_append(const crash_flash_t *flash, const crash_calls_t *calls)
{
    uint32_t last;
    if(flash == NULL) return false;
    const uint32_t next = next_place(flash, &last);
    return (next < CRASH_LOG_RECORDS) && (last == calls->sequence) && program_at(flash, next, calls);
}

bool crash_calls_read(const crash_flash_t *flash, uint32_t sequence, crash_calls_t *out)
{
    for(uint32_t i = CRASH_LOG_RECORDS; (flash != NULL) && (i != 0u); i--)
    {
        memcpy(out, flash->map(CRASH_LOG_BASE + ((i - 1u) * (uint32_t)sizeof(*out))), sizeof(*out));
        if(crash_calls_valid(out) && (out->sequence == sequence)) return true;
    }
    memset(out, 0, sizeof(*out));
    return false;
}

bool crash_log_read(const crash_flash_t *flash, uint32_t back, crash_record_t *out)
{
    bool blank;
    if(flash == NULL) return false;
    for(uint32_t i = CRASH_LOG_RECORDS; i != 0u; i--)
    {
        if(read_at(flash, i - 1u, out, &blank) && (out->kind != (uint8_t)CRASH_CALLS) &&
           (back-- == 0u)) return true;
    }
    memset(out, 0, sizeof(*out));
    return false;
}

static uint32_t times_check(const crash_times_t *t)
{
    return ~(t->magic ^ t->age_ms[0] ^ (t->age_ms[1] << 1u));
}

static uint32_t add_ms(uint32_t a, uint32_t b)
{
    return (b > (UINT32_MAX - a)) ? UINT32_MAX : (a + b);
}

bool crash_may_reset(crash_times_t *t, uint32_t uptime_ms)
{
    if((t->magic != CRASH_TIMES_MAGIC) || (t->check != times_check(t)))
    {
        t->magic = CRASH_TIMES_MAGIC;
        t->age_ms[0] = UINT32_MAX;
        t->age_ms[1] = UINT32_MAX;
    }
    const bool third = add_ms(t->age_ms[1], uptime_ms) < CRASH_RESET_WINDOW_MS;
    t->age_ms[1] = add_ms(t->age_ms[0], uptime_ms);
    t->age_ms[0] = 0u;
    t->check = times_check(t);
    return !third;
}

/* Byte 0: part, copy << 4. 1: low byte of the sequence. 2-3: a small value,
 * 4-7: a word, both big-endian. */
void crash_frame_encode(const crash_record_t *r, uint8_t part, uint8_t copy, uint8_t d[8])
{
    can_log_crash_t m = { .part = part, .copy = copy, .number_low = (uint8_t)r->sequence };
    switch(part)
    {
    case 0u: m.kind = r->kind; m.reason = r->reason;       m.run = r->boot;              break;
    case 1u: m.stuck_tasks = (uint16_t)r->stuck_tasks;     m.pc = r->pc;                 break;
    case 2u: m.reset_cause = r->reset_flags;               m.lr = r->lr;                 break;
    case 3u: m.number_high = (uint16_t)(r->sequence >> 8u); m.cfsr = r->cfsr;            break;
    case 4u: m.board = r->board;                           m.firmware = r->firmware_crc; break;
    case 5u:                                               m.uptime = r->uptime_ms;      break;
    default:                                               m.detail = r->detail;         break;
    }
    can_log_crash_pack(&m, d);
}

bool crash_frame_decode(crash_record_t *r, uint8_t *have, const uint8_t d[8])
{
    can_log_crash_t m;
    can_log_crash_unpack(d, &m);
    const uint8_t part = m.part;
    if(part >= CRASH_FRAME_PARTS) return false;
    if((*have == 0u) || ((uint8_t)r->sequence != m.number_low))
    {
        memset(r, 0, sizeof(*r));
        r->sequence = m.number_low;
        *have = 0u;
    }
    switch(part)
    {
    case 0u: r->kind = m.kind; r->reason = m.reason;    r->boot = m.run;              break;
    case 1u: r->stuck_tasks = m.stuck_tasks;            r->pc = m.pc;                 break;
    case 2u: r->reset_flags = (uint8_t)m.reset_cause;   r->lr = m.lr;                 break;
    case 3u: r->sequence |= (uint32_t)m.number_high << 8u; r->cfsr = m.cfsr;          break;
    case 4u: r->board = (uint8_t)m.board;               r->firmware_crc = m.firmware; break;
    case 5u: r->uptime_ms = m.uptime;                   break;
    default: r->detail = m.detail;                      break;
    }
    *have |= (uint8_t)(1u << part);
    return *have == ((1u << CRASH_FRAME_PARTS) - 1u);
}

/* Parts 7 to 13: byte 0 and 1 as above, then two addresses of 24 bits. Bit 23: code in
 * the fast RAM at 0, else in the flash at 0x08000000. */
static uint32_t calls_place(const crash_calls_t *calls, uint32_t index)
{
    const uint32_t a = (index < CRASH_CALLS_MAX) ? calls->address[index] : 0u;
    return (a == 0u) ? 0u : ((a & 0x007FFFFFu) | ((a < 0x08000000u) ? 0x00800000u : 0u));
}

void crash_calls_encode(const crash_calls_t *calls, uint8_t part, uint8_t copy, uint8_t d[8])
{
    const can_log_crash_t m = {
        .part = (uint8_t)(CRASH_FRAME_PARTS + part),
        .copy = copy,
        .number_low = (uint8_t)calls->sequence,
        .call_newer = calls_place(calls, 2u * (uint32_t)part),
        .call_older = calls_place(calls, (2u * (uint32_t)part) + 1u) };
    can_log_crash_pack(&m, d);
}

void crash_calls_decode(crash_calls_t *calls, const uint8_t d[8])
{
    can_log_crash_t m;
    can_log_crash_unpack(d, &m);
    const uint8_t part = m.part;
    if((part < CRASH_FRAME_PARTS) || (part >= (CRASH_FRAME_PARTS + CRASH_CALLS_PARTS))) return;
    if((calls->kind != (uint8_t)CRASH_CALLS) || ((uint8_t)calls->sequence != m.number_low))
    {
        memset(calls, 0, sizeof(*calls));
        calls->kind = CRASH_CALLS;
        calls->sequence = m.number_low;
    }
    for(uint32_t i = 0u; i < 2u; i++)
    {
        const uint32_t index = (2u * (uint32_t)(part - CRASH_FRAME_PARTS)) + i;
        const uint32_t a = (i == 0u) ? m.call_newer : m.call_older;
        if((index >= CRASH_CALLS_MAX) || (a == 0u)) continue;
        calls->address[index] = (a & 0x007FFFFFu) | (((a & 0x00800000u) != 0u) ? 0u : 0x08000000u);
        if(calls->count <= index) calls->count = (uint8_t)(index + 1u);
    }
}
