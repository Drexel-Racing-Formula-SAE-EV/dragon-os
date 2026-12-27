/* event_store.c - see event_store.h. Author: Mahad Faisal* (2026) */
#include "platform/log/event_store.h"

#include <stddef.h>
#include <string.h>

#include "platform/lib/crc.h"

#define PAGES       (EVENT_STORE_SIZE / (uint32_t)sizeof(event_page_t))
#define PAGE_WORDS  ((uint32_t)sizeof(event_page_t) / 4u)
#define ROOM_NEEDED 64u         /* pages; with less a start erases */
#define WAIT_MS     200u

static uint32_t address(uint32_t place) { return EVENT_STORE_BASE + (place * (uint32_t)sizeof(event_page_t)); }

static bool is_blank(const crash_flash_t *flash, uint32_t place)
{
    uint32_t word[PAGE_WORDS];
    memcpy(word, flash->map(address(place)), sizeof(word));
    for(uint32_t i = 0u; i < PAGE_WORDS; i++)
    {
        if(word[i] != UINT32_MAX) return false;
    }
    return true;
}

static uint32_t page_crc(const event_page_t *p) { return crc32_zlib(0u, p, offsetof(event_page_t, crc)); }

bool event_store_read(const crash_flash_t *flash, uint32_t back, event_page_t *out)
{
    for(uint32_t i = PAGES; (flash != NULL) && (i != 0u); i--)
    {
        memcpy(out, flash->map(address(i - 1u)), sizeof(*out));
        if((out->version == 1u) && (out->count <= EVENT_PAGE_NOTES) && (out->crc == page_crc(out)) &&
           (back-- == 0u)) return true;
    }
    memset(out, 0, sizeof(*out));
    return false;
}

/* Behind the last used page, also when a power-off cut that one short. */
static uint32_t first_free(const crash_flash_t *flash)
{
    uint32_t place = PAGES;
    while((place != 0u) && is_blank(flash, place - 1u)) place--;
    return place;
}

void event_store_start(event_store_t *s, const crash_flash_t *flash, const event_source_t *source,
                       uint8_t board, uint32_t firmware_crc, bool may_erase)
{
    event_page_t last;
    *s = (event_store_t){ .flash = flash, .source = source };
    if(flash == NULL) return;
    (void)event_store_read(flash, 0u, &last);
    s->page = (event_page_t){ .run = last.run + 1u, .board = board, .version = 1u, .firmware_crc = firmware_crc };
    s->place = first_free(flash);
    if(may_erase && ((PAGES - s->place) < ROOM_NEEDED) && flash->erase(EVENT_STORE_BASE, EVENT_STORE_SIZE))
    {
        s->place = first_free(flash);
    }
}

bool event_store_full(const event_store_t *s)
{
    return (s->flash == NULL) || (s->place >= PAGES) || (s->pages >= EVENT_STORE_RUN_PAGES);
}

/* Number of the oldest event not yet saved, in s->next. False: there is none. */
static bool waiting(event_store_t *s, uint32_t *next)
{
    uint32_t first;
    s->source->range(&first, next);
    if((int32_t)(first - s->next) > 0)
    {
        s->lost += first - s->next;
        s->next = first;
    }
    return s->next != *next;
}

static void fill_page(event_store_t *s, uint32_t now_ms)
{
    uint32_t next;
    event_note_t oldest;
    if(!waiting(s, &next) || !s->source->read(s->next, &oldest)) return;
    if(((next - s->next) < EVENT_PAGE_NOTES) && ((int32_t)(now_ms - oldest.ms) < (int32_t)WAIT_MS)) return;
    s->page.count = 0u;
    memset(s->page.note, 0, sizeof(s->page.note));
    for(; (s->next != next) && (s->page.count < EVENT_PAGE_NOTES); s->next++)
    {
        if(s->source->read(s->next, &s->page.note[s->page.count])) s->page.count++;
        else s->lost++;
    }
    s->page.crc = page_crc(&s->page);
    s->word = (uint8_t)PAGE_WORDS;
}

void event_store_poll(event_store_t *s, uint32_t now_ms)
{
    if(event_store_full(s)) return;
    if(s->word == 0u) fill_page(s, now_ms);
    while(s->word != 0u)
    {
        const uint32_t i = PAGE_WORDS - s->word;
        const uint32_t *const words = (const uint32_t *)(const void *)&s->page;
        if(!s->flash->program(address(s->place) + (i * 4u), &words[i], 1u))
        {
            s->word = (uint8_t)PAGE_WORDS;  /* again in the next page, at the next poll */
            s->place++;
            s->pages++;
            return;
        }
        s->word--;
        if(s->word == 0u)
        {
            s->place++;
            s->pages++;
        }
    }
}

void event_store_skip(event_store_t *s, uint32_t now_ms, uint32_t keep_ms)
{
    uint32_t next;
    event_note_t oldest;
    if(event_store_full(s)) return;
    while(waiting(s, &next) && s->source->read(s->next, &oldest) &&
          ((int32_t)(now_ms - oldest.ms) > (int32_t)keep_ms)) s->next++;
}
