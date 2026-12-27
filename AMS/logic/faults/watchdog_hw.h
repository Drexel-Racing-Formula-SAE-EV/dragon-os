/*
 * watchdog_hw.h
 * Author: Mahad Faisal* (2026)
 *
 * platform/hw/watchdog.h with the AMS's time, only in builds with AMS_ENABLE_IWDG. For
 * ams_watchdog.c. The PC tests have their own version in host_tests/standin/.
 */
#ifndef WATCHDOG_HW_H
#define WATCHDOG_HW_H

static inline bool watchdog_hw_start_begun(void) { return watchdog_start_begun(); }

static inline bool watchdog_start_hw(void)
{
    if(!AMS_ENABLE_IWDG) return false;
    if(!g_watchdog_hw_started) g_watchdog_hw_started = watchdog_start(AMS_IWDG_TIMEOUT_MS);
    return g_watchdog_hw_started;
}

static inline void watchdog_feed_hw(void)
{
    if(AMS_ENABLE_IWDG) watchdog_feed();
}

#endif
