/* event_store_test.c - events in flash: power-off at every word, full, erase, lost and skipped events.
 * Author: Mahad Faisal* (2026) */
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "platform/log/event_store.h"

#define RING 64u
#define PAGES (EVENT_STORE_SIZE / 64u)
static uint8_t mem[EVENT_STORE_SIZE];
static uint32_t words_left, erases, programs;
static event_note_t ring[RING];
static uint32_t head;

static const uint8_t *map(uint32_t a) { return &mem[a - EVENT_STORE_BASE]; }
static bool erase(uint32_t a, uint32_t n)
{
    CHECK(a == EVENT_STORE_BASE && n == EVENT_STORE_SIZE);
    memset(mem, 0xFF, sizeof(mem));
    erases++;
    return true;
}
static bool program(uint32_t a, const uint32_t *w, uint32_t n)
{
    CHECK(n == 1u && a >= EVENT_STORE_BASE && a + 4u <= EVENT_STORE_BASE + EVENT_STORE_SIZE);
    if(words_left == 0u) return false;
    words_left--;
    programs++;
    uint32_t old;
    memcpy(&old, &mem[a - EVENT_STORE_BASE], 4u);
    CHECK(old == UINT32_MAX);       /* never twice without an erase */
    memcpy(&mem[a - EVENT_STORE_BASE], w, 4u);
    return true;
}
static const crash_flash_t flash = { map, erase, program };

static void range(uint32_t *first, uint32_t *next) { *first = (head < RING) ? 0u : head - RING + 1u; *next = head; }
static bool read_note(uint32_t n, event_note_t *out)
{
    uint32_t first, next;
    *out = ring[n % RING];
    range(&first, &next);
    return n >= first && n < next;
}
static const event_source_t source = { range, read_note };
static void add(uint32_t ms) { ring[head % RING] = (event_note_t){ .ms = ms, .value = -(int32_t)head, .id = (uint8_t)head }; head++; }

static event_store_t s;
static event_page_t p;
static void start(bool may_erase) { head = 0u; event_store_start(&s, &flash, &source, CRASH_BOARD_ECU, 0xABCDu, may_erase); }

int main(void)
{
    words_left = UINT32_MAX;
    memset(mem, 0xFF, sizeof(mem));
    CHECK(!event_store_read(&flash, 0u, &p) && !event_store_read(NULL, 0u, &p));

    start(true);
    event_store_poll(&s, 0u);
    CHECK(programs == 0u);
    add(1000u); event_store_poll(&s, 1199u); CHECK(programs == 0u);     /* waits for more */
    event_store_poll(&s, 1200u); CHECK(programs == 16u);
    CHECK(event_store_read(&flash, 0u, &p) && p.run == 1u && p.count == 1u && p.board == CRASH_BOARD_ECU &&
          p.note[0].ms == 1000u && p.firmware_crc == 0xABCDu);
    for(uint32_t i = 0u; i < 5u; i++) add(2000u);
    event_store_poll(&s, 2000u); CHECK(event_store_read(&flash, 0u, &p) && p.count == 4u && p.note[3].id == 4u);
    event_store_poll(&s, 2000u); CHECK(programs == 32u);                /* the fifth waits */
    event_store_poll(&s, 2200u); CHECK(event_store_read(&flash, 0u, &p) && p.count == 1u && p.note[0].value == -5);
    CHECK(event_store_read(&flash, 2u, &p) && p.note[0].ms == 1000u && !event_store_read(&flash, 3u, &p));

    /* The power goes off after each number of words: earlier pages stay, the next run goes on behind. */
    for(uint32_t cut = 0u; cut < 16u; cut++)
    {
        event_page_t before;
        start(true);
        const uint32_t run = s.page.run;
        add(10u); event_store_poll(&s, 500u);
        CHECK(event_store_read(&flash, 0u, &before) && before.run == run);
        add(600u); words_left = cut; event_store_poll(&s, 900u); words_left = 0u;
        CHECK(event_store_read(&flash, 0u, &p) && memcmp(&p, &before, sizeof(p)) == 0);
        words_left = UINT32_MAX;
    }

    /* A word that fails: the page is written again in the next place, nothing is lost. */
    start(true);
    add(1u); words_left = 7u; event_store_poll(&s, 300u); words_left = UINT32_MAX; event_store_poll(&s, 500u);
    CHECK(event_store_read(&flash, 0u, &p) && p.run == s.page.run && p.note[0].ms == 1u && s.lost == 0u);

    /* Too many at once: the ones that the RAM dropped are counted. */
    start(true);
    for(uint32_t i = 0u; i < RING + 9u; i++) add(5u);
    while(s.next != head) event_store_poll(&s, 1000u);
    CHECK(s.lost == 10u);

    /* On the SD card: only the last ones stay ready. */
    start(true);
    const uint32_t programmed = programs;
    add(1000u); add(9000u);
    event_store_skip(&s, 12000u, 5000u); CHECK(s.next == 1u && programs == programmed && s.lost == 0u);
    event_store_poll(&s, 12000u);
    CHECK(event_store_read(&flash, 0u, &p) && p.count == 1u && p.note[0].ms == 9000u);

    /* One run can't fill it all, and a full one is erased at a start, if that is allowed. */
    erases = 0u;
    for(uint32_t run = 0u; run < 7u; run++)
    {
        start(true);
        while(!event_store_full(&s)) { for(uint32_t i = 0u; i < 4u; i++) add(1u); event_store_poll(&s, 1u); }
        CHECK(s.pages == EVENT_STORE_RUN_PAGES);
    }
    CHECK(erases == 0u);
    start(false); while(!event_store_full(&s)) { add(1u); event_store_poll(&s, 1000u); }
    CHECK(s.place == PAGES);
    start(false); CHECK(event_store_full(&s) && erases == 0u);
    CHECK(event_store_read(&flash, 0u, &p)); const uint32_t last = p.run;
    start(true); CHECK(erases == 1u && !event_store_full(&s) && s.place == 0u && s.page.run == last + 1u);

    event_store_start(&s, NULL, &source, 1u, 0u, true);                 /* no bootloader */
    event_store_poll(&s, 1u); event_store_skip(&s, 1u, 1u); CHECK(event_store_full(&s));
    CHECK(event_duration(655350u) == UINT16_MAX && event_duration(99u) == 9u && event_duration(UINT32_MAX) == UINT16_MAX);
    puts("PASS event store: power-off at every word, failed word, lost, skipped, full, erase");
    return 0;
}
