/*
 * event_save.h - the event log in the ECU's flash, for when the SD card is out or stopped.
 * Author: Mahad Faisal* (2026)
 *
 * Crashes have their own place in flash, ecu_crash.h. `crash events` lists what is here.
 */
#ifndef EVENT_SAVE_H
#define EVENT_SAVE_H
#include <stddef.h>
#include <stdint.h>

#include "app/app.h"
#include "platform/log/event_store.h"

/* Before the scheduler. */
void event_save_start(void);
/* Cooling task. Writes only when the car isn't ready to drive and the SD card doesn't log. */
void event_save_poll(const app_data_t *app, uint32_t now_ms);
void event_save_text(const event_page_t *page, uint8_t i, char *out, size_t size);
#endif
