/*
 * event_save.h - the event log in the AMS's flash.
 * Author: Mahad Faisal* (2026)
 *
 * Crashes and timelines have their own places. `fault events` lists what is here.
 */
#ifndef EVENT_SAVE_H
#define EVENT_SAVE_H
#include <stddef.h>
#include <stdint.h>

#include "platform/log/event_store.h"

/* Before the scheduler. */
void event_save_start(void);
/* Fan task. Writes only while BMS_OK is low. */
void event_save_poll(bool bms_ok, uint32_t now_ms);
void event_save_text(const event_page_t *page, uint8_t i, char *out, size_t size);
#endif
