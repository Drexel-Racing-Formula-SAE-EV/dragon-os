/* dfu_app_test.c - when a new image is confirmed, with the real flash addresses mapped on the PC.
 * Author: Mahad Faisal* (2026) */
#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#include "platform/boot/dfu_app.h"
#include "stm32f7xx.h"

fake_flash_t fake_flash_registers;
fake_mpu_t fake_mpu = {5u};
static int irq_off, resets, writes, barriers_without_mpu;
void __disable_irq(void) { irq_off++; }
void __enable_irq(void) { irq_off--; writes++; }
void __DSB(void) { if(fake_mpu.CTRL == 0u) barriers_without_mpu++; }
void __ISB(void) { }
void SCB_InvalidateDCache_by_Addr(uint32_t *at, int32_t size) { (void)at; (void)size; }
void SCB_CleanDCache_by_Addr(uint32_t *at, int32_t size) { (void)at; (void)size; }
void NVIC_SystemReset(void) { assert(irq_off == 1); resets++; }

int main(void)
{
    char line[160];
    void *const flash = mmap((void *)0x08000000, 0x200000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    void *const ram = mmap((void *)0x2007F000, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    assert(flash == (void *)0x08000000 && ram == (void *)0x2007F000);
    memset(flash, 0xFF, 0x200000);
    dfu_header_t *const h = (dfu_header_t *)(uintptr_t)DFU_APP_SLOT;
    h->payload_crc = 0x0012ABCDu;
    strcpy(h->version, "test");
    volatile uint32_t *const start = (volatile uint32_t *)(uintptr_t)DFU_START_ADDR;
    start[0] = 1u; start[1] = ~1u; start[2] = 4u;               /* one early crash, bootloader 4 */

    assert(!dfu_app_confirmed());
    (void)dfu_app_id_line(line, sizeof(line), DFU_BOARD_ECU);
    assert(strcmp(line, "DFU-ID board:2 boot:4 crc:0012ABCD confirmed:0 version:test") == 0);
    assert(strcmp(dfu_app_last_update(), dfu_event_str(DFU_EVENT_NONE)) == 0);

    dfu_app_poll(4999u, true, true);
    assert(start[0] == 1u && !dfu_app_confirmed());             /* too early for both */
    dfu_app_poll(5000u, false, true);
    assert(start[0] == DFU_RAN_HEALTHY && start[1] == 0u && !dfu_app_confirmed());
    dfu_app_poll(9000u, true, true);
    assert(dfu_app_confirmed() && writes == 1 && irq_off == 0);
    assert(fake_mpu.CTRL == 5u && barriers_without_mpu == 2 && fake_flash_registers.CR == FLASH_CR_LOCK);
    dfu_app_poll(9001u, true, true);
    assert(writes == 1);                                        /* once */

    dfu_app_enter_bootloader();
    const volatile uint32_t *const request = (const volatile uint32_t *)(uintptr_t)DFU_REQUEST_ADDR;
    assert(resets == 1 && request[0] == DFU_REQUEST_MAGIC && request[1] == ~DFU_REQUEST_MAGIC);
    puts("PASS update: a new image is confirmed once, after 5 s of healthy running");
    return 0;
}
