/* dfu_app.c - see dfu_app.h. Author: Mahad Faisal* (2026) */
#include "platform/boot/dfu_app.h"

#if (defined(AMS_CAN_BOOT) && AMS_CAN_BOOT) || (defined(ECU_USB_BOOT) && ECU_USB_BOOT)
#include <stdio.h>
#include "stm32f7xx.h"

#define CONFIRM ((volatile uint32_t *)(DFU_APP_SLOT + DFU_CONFIRM_OFFSET))

static const dfu_header_t *header(void) { return (const dfu_header_t *)DFU_APP_SLOT; }

uint32_t dfu_app_crc(void) { return header()->payload_crc; }
bool dfu_app_confirmed(void) { return *CONFIRM == 0u; }

int dfu_app_id_line(char *out, size_t size, uint32_t board)
{
    return snprintf(out, size, "DFU-ID board:%u boot:%u crc:%08lX confirmed:%u version:%.35s",
                    (unsigned)board, (unsigned)dfu_running_boot_version(), (unsigned long)dfu_app_crc(),
                    (unsigned)dfu_app_confirmed(), header()->version);
}

const char *dfu_app_last_update(void)
{
    const dfu_log_entry_t *const last = dfu_log_last((const uint8_t *)DFU_LOG_BASE, NULL);
    return dfu_event_str((last != NULL) ? last->event : 0u);
}

static void confirm(bool mpu_guards_flash)
{
    if(dfu_app_confirmed()) return;
    /* One word, once per update (about 16 us of flash stall). */
    __disable_irq();
    const uint32_t regions = MPU->CTRL;
    if(mpu_guards_flash)
    {
        MPU->CTRL = 0u;
        __DSB();
        __ISB();
    }
    FLASH->KEYR = 0x45670123u;
    FLASH->KEYR = 0xCDEF89ABu;
    FLASH->SR = FLASH_SR_EOP | FLASH_SR_OPERR | FLASH_SR_WRPERR | FLASH_SR_PGAERR |
                FLASH_SR_PGPERR | FLASH_SR_ERSERR;
    FLASH->CR = FLASH_CR_PSIZE_1 | FLASH_CR_PG;
    *CONFIRM = 0u;
    __DSB();
    while((FLASH->SR & FLASH_SR_BSY) != 0u) { }
    FLASH->CR = FLASH_CR_LOCK;
    SCB_InvalidateDCache_by_Addr((uint32_t *)CONFIRM, 32);
    if(mpu_guards_flash)
    {
        MPU->CTRL = regions;
        __DSB();
        __ISB();
    }
    __enable_irq();
}

void dfu_app_poll(uint32_t ran_ms, bool healthy, bool mpu_guards_flash)
{
    static bool s_marked, s_confirmed;
    if(!s_marked && (ran_ms >= DFU_EARLY_CRASH_MS))
    {
        dfu_mark_healthy();
        SCB_CleanDCache_by_Addr((uint32_t *)DFU_REQUEST_ADDR, 32);
        s_marked = true;
    }
    if(!s_confirmed && healthy && (ran_ms >= DFU_HEALTHY_MS))
    {
        confirm(mpu_guards_flash);
        s_confirmed = true;
    }
}

void dfu_app_enter_bootloader(void)
{
    volatile uint32_t *const request = (volatile uint32_t *)DFU_REQUEST_ADDR;
    __disable_irq();
    request[0] = DFU_REQUEST_MAGIC;
    request[1] = ~DFU_REQUEST_MAGIC;
    SCB_CleanDCache_by_Addr((uint32_t *)DFU_REQUEST_ADDR, 32);
    __DSB();
    NVIC_SystemReset();
}
#endif
