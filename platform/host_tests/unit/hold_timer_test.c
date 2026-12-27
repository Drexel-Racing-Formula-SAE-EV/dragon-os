/* hold_timer_test.c - limits, breaks, the clock's wrap, and the same answers as the loop that
 * both boards had by hand. Author: Mahad Faisal* (2026) */
#include <stdio.h>
#include <stdlib.h>

#include "platform/lib/hold_timer.h"

#define CHECK(condition) do { \
    if(!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        return EXIT_FAILURE; \
    } \
} while(0)

int main(void)
{
    hold_timer_t timer = {0};

    /* The first bad reading starts the time. */
    CHECK(!hold_timer(&timer, true, 1000u, 90u));
    CHECK(timer.on && (timer.since_ms == 1000u));
    CHECK(!hold_timer(&timer, true, 1089u, 90u));
    CHECK(hold_timer(&timer, true, 1090u, 90u));
    CHECK(hold_timer_ms(&timer, 1090u) == 90u);

    /* One good reading ends it. */
    CHECK(!hold_timer(&timer, false, 1091u, 90u));
    CHECK(!timer.on && (hold_timer_ms(&timer, 5000u) == 0u));

    /* Across the wrap of the clock. */
    CHECK(!hold_timer(&timer, true, UINT32_MAX - 39u, 90u));
    CHECK(!hold_timer(&timer, true, 49u, 90u));
    CHECK(hold_timer(&timer, true, 50u, 90u));

    /* A second start does not move the first one. */
    hold_timer_stop(&timer);
    hold_timer_start(&timer, 0u);
    hold_timer_start(&timer, 70u);
    CHECK(hold_timer_ms(&timer, 100u) == 100u);

    /* No timer counts as run out; 0 ms: at once, but only while it is active. */
    CHECK(hold_timer(NULL, true, 0u, 90u));
    hold_timer_stop(&timer);
    CHECK(hold_timer(&timer, true, 5u, 0u));
    CHECK(!hold_timer(&timer, false, 5u, 0u));

    bool running = false;
    uint32_t since = 0u, now = UINT32_MAX - 100000u, seed = 1u;
    for(uint32_t i = 0u; i < 200000u; i++)
    {
        seed = (seed * 1664525u) + 1013904223u;
        now += (seed >> 28u);
        const bool bad = ((seed >> 8u) & 63u) != 0u;
        if(!bad) running = false;
        else if(!running)
        {
            running = true;
            since = now;
        }
        CHECK(hold_timer(&timer, bad, now, 300u) == (running && ((uint32_t)(now - since) >= 300u)));
    }
    puts("PASS hold timer: limits, breaks, wrap, 200,000 random readings");
    return EXIT_SUCCESS;
}
