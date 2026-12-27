/* event_save.c - see event_save.h. Author: Mahad Faisal* (2026) */
#include "app/logging/event_save.h"

#include <stdio.h>

#include "app/logging/ecu_data_logger.h"
#include "app/logging/ecu_event_log.h"
#include "platform/health/event_flash.h"

#define CARD_START_MS 12000u    /* the card may take 10 s; until then the events wait in RAM */

static bool read_note(uint32_t number, event_note_t *out)
{
    ecu_event_row_t r;
    if(!ecu_event_log_read(number, &r)) return false;
    *out = (event_note_t){ .ms = r.ms, .value = r.value, .duration_10ms = event_duration(r.duration_ms),
                           .id = r.id, .edge = r.edge };
    return true;
}

void event_save_start(void)
{
    static const event_source_t source = { ecu_event_log_range, read_note };
    event_flash_start(&source, CRASH_BOARD_ECU);
}

void event_save_poll(const app_data_t *app, uint32_t now_ms)
{
    const bool on_card = ecu_data_logger_recording() && ecu_data_logger_card_ok(now_ms);
    if(on_card || (now_ms < CARD_START_MS)) event_flash_poll(false, now_ms);
    else if(app->rtd_mode != RTD_ENABLED) event_flash_poll(true, now_ms);
}

void event_save_text(const event_page_t *page, uint8_t i, char *out, size_t size)
{
    static const char *const edge[] = { "start", "end", "active" };
    const event_note_t *const n = &page->note[i];
    (void)snprintf(out, size, "run %lu %lu ms: %s %s after %lu ms, value %ld", (unsigned long)page->run,
                   (unsigned long)n->ms, ecu_event_name(n->id), edge[n->edge % 3u],
                   (unsigned long)n->duration_10ms * 10u, (long)n->value);
}
