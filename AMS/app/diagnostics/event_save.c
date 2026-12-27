/* event_save.c - see event_save.h. Author: Mahad Faisal* (2026) */
#include "app/diagnostics/event_save.h"

#include <stdio.h>

#include "app/diagnostics/ams_event_log.h"
#include "platform/health/event_flash.h"

#define HAS_PLACE 0x80u         /* in edge: value is segment, number, 16 bits of value */

static bool read_note(uint32_t number, event_note_t *out)
{
    der_event_t e;
    if(!ams_event_log_read(number, &e)) return false;
    *out = (event_note_t){ .ms = e.ms, .value = e.value, .duration_10ms = event_duration(e.duration_ms),
                           .id = e.id, .edge = e.edge };
    if(e.segment != 0u)
    {
        out->edge |= HAS_PLACE;
        out->value = (int32_t)(((uint32_t)e.segment << 24) | ((uint32_t)e.index << 16) | (uint16_t)e.value);
    }
    return true;
}

void event_save_start(void)
{
    static const event_source_t source = { ams_event_log_range, read_note };
    event_flash_start(&source, CRASH_BOARD_AMS);
}

void event_save_poll(bool bms_ok, uint32_t now_ms)
{
    if(!bms_ok) event_flash_poll(true, now_ms);
}

void event_save_text(const event_page_t *page, uint8_t i, char *out, size_t size)
{
    static const char *const edge[] = { "start", "end", "active" };
    const event_note_t *const n = &page->note[i];
    const char *const name = ams_event_name(n->id);
    const bool place = (n->edge & HAS_PLACE) != 0u;
    const uint32_t v = (uint32_t)n->value;
    const int used = snprintf(out, size, "run %lu %lu ms: %s %s after %lu ms, value %ld", (unsigned long)page->run,
                              (unsigned long)n->ms, (name != NULL) ? name : "?", edge[(n->edge & 0x0Fu) % 3u],
                              (unsigned long)n->duration_10ms * 10u, place ? (long)(int16_t)v : (long)n->value);
    if(place && (used > 0) && ((size_t)used < size))
    {
        (void)snprintf(&out[used], size - (size_t)used, ", segment %u number %u",
                       (unsigned)(v >> 24), (unsigned)((v >> 16) & 0xFFu));
    }
}
