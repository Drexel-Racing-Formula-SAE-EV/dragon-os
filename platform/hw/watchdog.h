/*
 * watchdog.h - the independent watchdog: start and feed.
 * Author: Mahad Faisal* (2026)
 *
 * What has to be fine before a board feeds it stays with the board. Once started it cannot be
 * stopped until the reset. The start and every feed also go to late_timer.h, which looks at the
 * program shortly before the watchdog resets it.
 */
#ifndef PLATFORM_WATCHDOG_H
#define PLATFORM_WATCHDOG_H
#include <stdbool.h>
#include <stdint.h>

#include "stm32f7xx.h"

/* 32 kHz clock divided by 64: steps of 2 ms, at most 8 s. */
#define WATCHDOG_PRESCALER 4u
#define WATCHDOG_STEPS_MAX 4095u
static inline uint32_t watchdog_reload(uint32_t timeout_ms)
{
    const uint32_t steps = (timeout_ms * 32u) / 64u;
    return ((steps == 0u) ? 1u : ((steps > WATCHDOG_STEPS_MAX) ? WATCHDOG_STEPS_MAX : steps)) - 1u;
}

/* A little at a time, never waits: call it again until it returns true. It is true only after
 * the chip has taken over the time. */
bool watchdog_start(uint32_t timeout_ms);
/* watchdog_start() has touched the chip, so there is no way back. */
bool watchdog_start_begun(void);
/* All at once, without looking whether the chip has taken over the time. */
void watchdog_start_now(uint32_t timeout_ms);
/* Does nothing before the start. */
void watchdog_feed(void);

/* For long work such as erasing flash: also feeds one that the bootloader has started, and does
 * nothing when none runs. late_timer.h does not see it. */
static inline void watchdog_feed_any(void) { IWDG->KR = 0xAAAAu; }
#endif
