/* run_stats.c - see run_stats.h. Author: Mahad Faisal* (2026) */
#include "platform/log/run_stats.h"
#include "can/generated/ams_ecu_messages.h"
#include "platform/lib/num.h"

void can_errors_note(can_errors_t *e, uint32_t lec)
{
    switch(lec)
    {
    case 1u: e->stuff++; break;
    case 2u: e->form++;  break;
    case 3u: e->ack++;   break;
    case 4u:
    case 5u: e->bit++;   break;
    case 6u: e->crc++;   break;
    default: break;
    }
}

uint16_t run_stats_permille(uint64_t cycles, uint32_t ms, uint32_t cycles_per_ms)
{
    const uint64_t window = (uint64_t)ms * cycles_per_ms;
    const uint64_t load = (window != 0u) ? ((cycles * 1000u) / window) : 0u;
    return (uint16_t)((load > 1000u) ? 1000u : load);
}

uint16_t run_stats_10us(uint32_t cycles, uint32_t cycles_per_ms)
{
    return sat_u16(cycles / (cycles_per_ms / 100u));
}

void run_stats_task_encode(const run_task_t *t, uint8_t d[8])
{
    const can_log_task_t m = {
        .task = t->task,
        .not_a_number = (t->fpu & 1u) != 0u,
        .divided_by_0 = (t->fpu & 2u) != 0u,
        .too_large = (t->fpu & 4u) != 0u,
        .processor_time = t->cpu_permille,
        .longest = t->longest_10us,
        .stack_free = t->stack_free };
    can_log_task_pack(&m, d);
}

static uint8_t since(uint32_t now, uint32_t last)
{
    const uint32_t n = now - last;
    return (n > 255u) ? UINT8_MAX : (uint8_t)n;
}

void can_errors_encode(const can_errors_t *now, const can_errors_t *last, uint8_t transmit,
                       uint8_t receive, uint8_t sequence, uint8_t d[8])
{
    const can_log_can_errors_t m = {
        .sequence = sequence,
        .stuff = since(now->stuff, last->stuff),
        .form = since(now->form, last->form),
        .acknowledge = since(now->ack, last->ack),
        .bit = since(now->bit, last->bit),
        .crc = since(now->crc, last->crc),
        .transmit_count = transmit,
        .receive_count = receive };
    can_log_can_errors_pack(&m, d);
}

uint32_t rtos_pair(uint32_t high, uint32_t low)
{
    return (((high > 255u) ? 255u : high) << 8u) | ((low > 255u) ? 255u : low);
}

void rtos_page_encode(rtos_page_t kind, uint8_t which, uint32_t a, uint32_t b, uint32_t c, uint8_t d[8])
{
    can_log_waits_t m = { .about = (uint8_t)kind, .number = which };
    switch(kind)
    {
    case RTOS_TASK:
        m.late = sat_u16(a);
        m.skipped = sat_u16(b);
        m.longest_cycle = sat_u16(c);
        break;
    case RTOS_INTERRUPTS:
        m.processor_time = sat_u16(a);
        m.longest = sat_u16(b);
        m.per_second = sat_u16(c);
        break;
    case RTOS_LOCK:             /* b and c: rtos_pair() */
        m.longest_wait = sat_u16(a);
        m.waited = (uint8_t)(b >> 8u);
        m.held = (uint8_t)b;
        m.waits = (uint8_t)(c >> 8u);
        m.time_outs = (uint8_t)c;
        break;
    case RTOS_QUEUE:
        m.most_used = sat_u16(a);
        m.size = sat_u16(b);
        m.lost = sat_u16(c);
        break;
    case RTOS_INTERRUPTS_OFF:
        m.longest_off = sat_u16(a);
        m.code = (b << 16u) | (c & 0xFFFFu);
        break;
    }
    can_log_waits_pack(&m, d);
}
