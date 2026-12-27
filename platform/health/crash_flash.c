/*
 * crash_flash.c - erase and program the crash log. See crash_log.h.
 *
 *
 * Start-up only: the core stalls while the flash works, up to 1 s per sector.
 * Author: Mahad Faisal* (2026)
 */
#include "platform/log/crash_log.h"

#include <stddef.h>

#if (defined(AMS_CAN_BOOT) && AMS_CAN_BOOT) || (defined(ECU_USB_BOOT) && ECU_USB_BOOT)
#include "platform/boot/dfu_shared.h"
#include "platform/hw/flash.h"

static void drop_cache(void)
{
    if((SCB->CCR & SCB_CCR_DC_Msk) != 0u)
    {
        SCB_InvalidateDCache_by_Addr((uint32_t *)CRASH_LOG_BASE, (int32_t)CRASH_LOG_SIZE);
    }
}

static bool in_log(uint32_t address, uint32_t length)
{
    return (address >= CRASH_LOG_BASE) && (length <= CRASH_LOG_SIZE) &&
           ((address - CRASH_LOG_BASE) <= (CRASH_LOG_SIZE - length));
}

static bool erase(uint32_t address, uint32_t length)
{
    /* One bank: the 32K sectors 2 and 3. Two banks: the 64K sector 4. */
    const bool dual = flash_two_banks();
    const bool ok = (address == CRASH_LOG_BASE) && (length == CRASH_LOG_SIZE) &&
                    flash_erase_sectors(dual ? 4u : 2u, dual ? 4u : 3u);
    drop_cache();
    return ok;
}

static bool program(uint32_t address, const uint32_t *words, uint32_t count)
{
    bool ok = in_log(address, count * 4u);
    for(; ok && (count != 0u); count--, address += 4u) ok = flash_write_word(address, *words++, true);
    drop_cache();
    return ok;
}

static const uint8_t *map(uint32_t address) { return (const uint8_t *)(uintptr_t)address; }

const crash_flash_t *crash_flash(void)
{
    static const crash_flash_t flash = { map, erase, program };
    return &flash;
}
uint32_t crash_image_crc(void)
{
    return ((const dfu_header_t *)DFU_APP_SLOT)->payload_crc;
}
#else
const crash_flash_t *crash_flash(void) { return NULL; }
uint32_t crash_image_crc(void) { return 0u; }
#endif
