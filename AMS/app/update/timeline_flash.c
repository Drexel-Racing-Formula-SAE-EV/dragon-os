/* timeline_flash.c - see timeline_flash.h. Author: Mahad Faisal* (2026) */
#include "app/update/timeline_flash.h"

#include <stddef.h>

#include "FreeRTOS.h"
#include "platform/health/timeline.h"
#include "platform/hw/flash.h"
#include "task.h"

#if defined(AMS_CAN_BOOT) && AMS_CAN_BOOT
_Static_assert(sizeof(timeline_t) <= TIMELINE_FLASH_PLACE, "a timeline must fit its place");

#define WORDS         (sizeof(timeline_t) / 4u)
#define WORDS_PER_POLL 64u

static uint32_t place;          /* TIMELINE_FLASH_PLACES: full */
static uint32_t written;        /* words of the current timeline */

static const volatile uint32_t *address(uint32_t number)
{
    return (const volatile uint32_t *)(uintptr_t)(TIMELINE_FLASH_BASE + (number * TIMELINE_FLASH_PLACE));
}

static bool is_blank(uint32_t number)
{
    const volatile uint32_t *const at = address(number);
    for(uint32_t i = 0u; i < WORDS; i++)
    {
        if(at[i] != UINT32_MAX) return false;
    }
    return true;
}

/* A place that a power-off left half written counts as used. */
static void find_place(void)
{
    place = 0u;
    while((place < TIMELINE_FLASH_PLACES) && !is_blank(place)) place++;
}

static void erase_all(void)
{
    /* One bank: the 256K sector 10. Two banks: the 128K sectors 20 and 21. */
    const bool dual = flash_two_banks();
    (void)flash_erase_sectors(dual ? 0x18u : 10u, dual ? 0x19u : 10u);
}

/* The state word comes last: without it nobody takes the place for a timeline. */
static bool write_next(const timeline_t *t)
{
    const uint32_t i = (written + 1u) % WORDS;
    const uint32_t word = ((const uint32_t *)t)[i];
    const uint32_t to = (uint32_t)(uintptr_t)address(place) + (i * 4u);
    const bool ok = flash_write_word(to, word, false) && (address(place)[i] == word);
    written++;
    if(ok && (written < WORDS)) return true;
    /* The places behind the first blank one are blank. */
    written = 0u;
    place++;
    if(ok) timeline_release();
    return false;
}

void timeline_flash_start(void)
{
    find_place();
    if(place >= TIMELINE_FLASH_PLACES)
    {
        erase_all();
        find_place();
    }
    const timeline_t *t;
    while((place < TIMELINE_FLASH_PLACES) && ((t = timeline_frozen()) != NULL))
    {
        while(write_next(t)) watchdog_feed_any();
    }
}

void timeline_flash_poll(bool bms_ok)
{
    const timeline_t *const t = timeline_frozen();
    if(bms_ok || (t == NULL) || (place >= TIMELINE_FLASH_PLACES)) return;
    for(uint32_t i = 0u; i < WORDS_PER_POLL; i++)
    {
        /* The command line and the update use the same registers. */
        taskENTER_CRITICAL();
        const bool more = write_next(t);
        taskEXIT_CRITICAL();
        if(!more) return;
    }
}
#else
void timeline_flash_start(void) {}
void timeline_flash_poll(bool bms_ok) { (void)bms_ok; }
#endif
