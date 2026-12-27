/*
 * event_store.h - keeps a board's event log in flash, so that it survives a power-off.
 * Author: Mahad Faisal* (2026)
 *
 * The board keeps its newest events in RAM anyway. This takes them from there four at a time
 * and appends them as pages of 64 bytes. The CRC is written last, so a page that a power-off
 * cut short is skipped. The place is erased only at a start that finds it nearly full.
 */
#ifndef EVENT_STORE_H
#define EVENT_STORE_H
#include <stdbool.h>
#include <stdint.h>

#include "platform/log/crash_log.h"

#define EVENT_STORE_BASE 0x081E0000u    /* platform/boot/dfu_shared.h has the flash map */
#define EVENT_STORE_SIZE 0x00020000u
#define EVENT_STORE_RUN_PAGES 256u      /* most for one run: a flickering input can't fill it all */

typedef struct
{
    uint32_t ms;            /* since the start of the board */
    int32_t value;          /* what it means depends on the event */
    uint16_t duration_10ms; /* at most 65535 */
    uint8_t id;             /* the board's own number */
    uint8_t edge;           /* start 0, end 1, still going on 2 */
} event_note_t;

#define EVENT_PAGE_NOTES 4u
typedef struct
{
    uint32_t run;           /* 1.. , of those that saved something */
    uint8_t board;          /* CRASH_BOARD_* */
    uint8_t count;
    uint8_t version;        /* 1 */
    uint8_t reserved;
    event_note_t note[EVENT_PAGE_NOTES];
    uint32_t firmware_crc;
    uint32_t crc;           /* CRC-32 of the 60 bytes above */
} event_page_t;
_Static_assert(sizeof(event_page_t) == 64u, "event page layout");

/* The board's log in RAM. Events are numbered from 0; range gives the ones still there. */
typedef struct
{
    void (*range)(uint32_t *first, uint32_t *next);
    bool (*read)(uint32_t number, event_note_t *out);
} event_source_t;

typedef struct
{
    const crash_flash_t *flash;
    const event_source_t *source;
    event_page_t page;
    uint32_t place;         /* next free page */
    uint32_t pages;         /* used by this run */
    uint32_t next;          /* number of the next event to save */
    uint32_t lost;          /* gone from the RAM before they were saved */
    uint8_t word;           /* of page still to write, 0: no page waits */
} event_store_t;

static inline uint16_t event_duration(uint32_t ms) { return (ms >= 655350u) ? UINT16_MAX : (uint16_t)(ms / 10u); }

/* Outputs off, before the scheduler. flash NULL: saves nothing. may_erase: nobody else has
 * something in the sector, so it may be erased when it is nearly full. */
void event_store_start(event_store_t *s, const crash_flash_t *flash, const event_source_t *source,
                       uint8_t board, uint32_t firmware_crc, bool may_erase);
/* One task. Writes at most one page. A page waits until four events are there or the oldest is
 * 0.2 s old. */
void event_store_poll(event_store_t *s, uint32_t now_ms);
/* Instead of the poll while the events are safe elsewhere: drops those older than keep_ms. */
void event_store_skip(event_store_t *s, uint32_t now_ms, uint32_t keep_ms);
/* No room until the next start. */
bool event_store_full(const event_store_t *s);
/* back = 0: the newest intact page. False: there is none. */
bool event_store_read(const crash_flash_t *flash, uint32_t back, event_page_t *out);
#endif
