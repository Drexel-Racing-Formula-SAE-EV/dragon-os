/*
 * flash.h - erase and write the chip's own flash.
 * Author: Mahad Faisal* (2026)
 *
 * The core stands still while the flash works: up to 0.1 ms for a word, up to 4 s for a
 * 256K sector. So erase only at the start with the outputs off, and write from a running
 * program one word at a time with interrupts off. Only for the places in
 * platform/boot/dfu_shared.h that belong to the caller.
 */
#ifndef PLATFORM_FLASH_H
#define PLATFORM_FLASH_H
#include <stdbool.h>
#include <stdint.h>

#include "platform/hw/watchdog.h"

#define FLASH_ERRORS (FLASH_SR_OPERR | FLASH_SR_WRPERR | FLASH_SR_PGAERR | \
                      FLASH_SR_PGPERR | FLASH_SR_ERSERR)

static inline bool flash_two_banks(void) { return (FLASH->OPTCR & FLASH_OPTCR_nDBANK) == 0u; }

static inline void flash_unlock(void)
{
    if((FLASH->CR & FLASH_CR_LOCK) != 0u)
    {
        FLASH->KEYR = 0x45670123u;
        FLASH->KEYR = 0xCDEF89ABu;
    }
}
static inline void flash_lock(void) { FLASH->CR = FLASH_CR_LOCK; }

/* Until the flash is done. feed: only at the start, where nobody else feeds the watchdog. */
static inline bool flash_wait(bool feed)
{
    while((FLASH->SR & FLASH_SR_BSY) != 0u)
    {
        if(feed) watchdog_feed_any();
    }
    if(feed) watchdog_feed_any();
    const bool ok = (FLASH->SR & FLASH_ERRORS) == 0u;
    FLASH->SR = FLASH_ERRORS | FLASH_SR_EOP;
    return ok;
}

/* Start only. Sectors by their number in FLASH_CR: with two banks the second one starts at
 * 0x10. */
static inline bool flash_erase_sectors(uint32_t first, uint32_t last)
{
    bool ok = true;
    flash_unlock();
    (void)flash_wait(true);     /* drop what an earlier operation left */
    for(uint32_t sector = first; ok && (sector <= last); sector++)
    {
        FLASH->CR = FLASH_CR_PSIZE_1 | FLASH_CR_SER | (sector << FLASH_CR_SNB_Pos);
        FLASH->CR |= FLASH_CR_STRT;
        __DSB();
        ok = flash_wait(true);
    }
    flash_lock();
    return ok;
}

/* In a running program: interrupts off around it. */
static inline bool flash_write_word(uint32_t address, uint32_t word, bool feed)
{
    flash_unlock();
    FLASH->SR = FLASH_ERRORS | FLASH_SR_EOP;
    FLASH->CR = FLASH_CR_PSIZE_1 | FLASH_CR_PG;
    *(volatile uint32_t *)(uintptr_t)address = word;
    __DSB();
    const bool ok = flash_wait(feed);
    flash_lock();
    return ok;
}
#endif
