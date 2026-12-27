/*
 * hold_timer.h - has something lasted long enough?
 * Author: Mahad Faisal* (2026)
 *
 *   static hold_timer_t split;
 *   fault = hold_timer(&split, sensors_disagree, now_ms, 90u);
 *
 * The first bad reading starts the time and counts as 0 ms. One good reading stops it.
 * now_ms may wrap. All inline, so it also works in functions in fast memory.
 *
 * Not for a check that adds up the time between readings: the AMS over-temperature check
 * counts its first hot reading as one full period (logic/cells/temperature_fault.c).
 */
#ifndef PLATFORM_LIB_HOLD_TIMER_H
#define PLATFORM_LIB_HOLD_TIMER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "platform/lib/num.h"

typedef struct
{
    uint32_t since_ms;
    bool on;
} hold_timer_t;

/* Does nothing while it runs. The time is written first: another task may read the timer. */
NUM_INLINE void hold_timer_start(hold_timer_t *timer, uint32_t now_ms)
{
    if(timer->on) return;
    timer->since_ms = now_ms;
    __atomic_signal_fence(__ATOMIC_RELEASE);
    timer->on = true;
}

NUM_INLINE void hold_timer_stop(hold_timer_t *timer)
{
    timer->on = false;
}

/* How long it runs, 0 when it is stopped. */
NUM_INLINE uint32_t hold_timer_ms(const hold_timer_t *timer, uint32_t now_ms)
{
    return timer->on ? (uint32_t)(now_ms - timer->since_ms) : 0u;
}

/* True once active has been true for limit_ms without a break. No timer: true. */
NUM_INLINE bool hold_timer(hold_timer_t *timer, bool active, uint32_t now_ms, uint32_t limit_ms)
{
    if(timer == NULL) return true;
    if(!active)
    {
        hold_timer_stop(timer);
        return false;
    }
    hold_timer_start(timer, now_ms);
    return hold_timer_ms(timer, now_ms) >= limit_ms;
}

#endif
