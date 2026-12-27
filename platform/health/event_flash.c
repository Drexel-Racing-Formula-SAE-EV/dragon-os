/* event_flash.c - see event_flash.h. Author: Mahad Faisal* (2026) */
#include "platform/health/event_flash.h"

#include <stddef.h>

#define KEEP_MS 15000u          /* longer than the ECU takes to notice that its SD card is gone */

static event_store_t store;

#if (defined(AMS_CAN_BOOT) && AMS_CAN_BOOT) || (defined(ECU_USB_BOOT) && ECU_USB_BOOT)
#include "platform/boot/dfu_shared.h"
#include "platform/hw/flash.h"

#define SECTOR_START 0x081C0000u    /* with one bank the 256K sector 11 starts there */

/* With one bank the end of a large AMS image, which the ECU keeps for `ams flash`, is in the
 * same sector. */
static bool may_erase(uint8_t board)
{
    const dfu_header_t *const image = (const dfu_header_t *)(uintptr_t)DFU_ECU_IMAGE_ADDR;
    return flash_two_banks() || (board != CRASH_BOARD_ECU) || (image->magic != DFU_IMAGE_MAGIC) ||
           (image->payload_size <= (SECTOR_START - DFU_ECU_IMAGE_ADDR - DFU_HEADER_SIZE));
}

static const uint8_t *map(uint32_t address) { return (const uint8_t *)(uintptr_t)address; }

static void drop_cache(uint32_t address, uint32_t length)
{
    if((SCB->CCR & SCB_CCR_DC_Msk) != 0u)
    {
        SCB_InvalidateDCache_by_Addr((uint32_t *)(uintptr_t)(address & ~31u), (int32_t)length);
    }
}

static bool erase(uint32_t address, uint32_t length)
{
    const uint32_t sector = flash_two_banks() ? 0x1Bu : 11u;
    const bool ok = (address == EVENT_STORE_BASE) && (length == EVENT_STORE_SIZE) &&
                    flash_erase_sectors(sector, sector);
    drop_cache(address, length);
    return ok;
}

/* The bootloader's and the ECU's memory protection don't let a program write its flash, so that
 * is off for the one word, with interrupts off. */
static bool program(uint32_t address, const uint32_t *words, uint32_t count)
{
    bool ok = (address >= EVENT_STORE_BASE) && ((address - EVENT_STORE_BASE) <= (EVENT_STORE_SIZE - (count * 4u)));
    for(; ok && (count != 0u); count--, address += 4u, words++)
    {
        const uint32_t irq = __get_PRIMASK();
        __disable_irq();
        const uint32_t regions = MPU->CTRL;
        MPU->CTRL = 0u;
        __DSB();
        __ISB();
        ok = flash_write_word(address, *words, false);
        drop_cache(address, 32u);
        ok = ok && (*(const volatile uint32_t *)(uintptr_t)address == *words);
        MPU->CTRL = regions;
        __DSB();
        __ISB();
        __set_PRIMASK(irq);
    }
    return ok;
}

const crash_flash_t *event_flash(void)
{
    static const crash_flash_t flash = { map, erase, program };
    return &flash;
}

void event_flash_start(const event_source_t *source, uint8_t board)
{
    event_store_start(&store, event_flash(), source, board, crash_image_crc(), may_erase(board));
}
#else
const crash_flash_t *event_flash(void) { return NULL; }
void event_flash_start(const event_source_t *source, uint8_t board)
{
    event_store_start(&store, NULL, source, board, 0u, false);
}
#endif

void event_flash_poll(bool write, uint32_t now_ms)
{
    if(write) event_store_poll(&store, now_ms);
    else event_store_skip(&store, now_ms, KEEP_MS);
}

uint32_t event_flash_lost(void) { return store.lost; }
bool event_flash_full(void) { return event_store_full(&store); }
