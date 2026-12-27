/*
 * event_flash.h - the event log of a board in its flash: platform/log/event_store.h with the
 * chip's registers. Author: Mahad Faisal* (2026)
 *
 * The board decides when it may write: each word stops the core for up to 0.1 ms, 16 words per
 * poll. A build without the bootloader saves nothing, there the program may fill the place.
 */
#ifndef EVENT_FLASH_H
#define EVENT_FLASH_H
#include "platform/log/event_store.h"

#define EVENT_PAGES_SHOWN 10u      /* on the command line */

/* Where the pages are. NULL in a build without the bootloader. */
const crash_flash_t *event_flash(void);
/* Before the scheduler, outputs off. About 1 ms, up to 4 s in the rare start that erases. */
void event_flash_start(const event_source_t *source, uint8_t board);
/* One task. write false: the events are safe elsewhere, only the last 15 s are kept ready. */
void event_flash_poll(bool write, uint32_t now_ms);
/* Lost: not saved in time. Full: nothing more is saved until the next start. */
uint32_t event_flash_lost(void);
bool event_flash_full(void);
#endif
