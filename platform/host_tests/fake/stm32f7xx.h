/* The few chip registers that platform/boot/dfu_app.c uses, as variables of the test.
 * Author: Mahad Faisal* (2026) */
#ifndef FAKE_STM32F7XX_H
#define FAKE_STM32F7XX_H
#include <stdint.h>
typedef struct { volatile uint32_t KEYR, SR, CR; } fake_flash_t;
typedef struct { volatile uint32_t CTRL; } fake_mpu_t;
extern fake_flash_t fake_flash_registers;
extern fake_mpu_t fake_mpu;
#define FLASH (&fake_flash_registers)
#define MPU (&fake_mpu)
enum { FLASH_SR_EOP = 1, FLASH_SR_OPERR = 2, FLASH_SR_WRPERR = 0x10, FLASH_SR_PGAERR = 0x20, FLASH_SR_PGPERR = 0x40,
       FLASH_SR_ERSERR = 0x80, FLASH_SR_BSY = 0x10000, FLASH_CR_PG = 1, FLASH_CR_PSIZE_1 = 0x200 };
#define FLASH_CR_LOCK 0x80000000u
void __disable_irq(void);
void __enable_irq(void);
void __DSB(void);
void __ISB(void);
void SCB_InvalidateDCache_by_Addr(uint32_t *at, int32_t size);
void SCB_CleanDCache_by_Addr(uint32_t *at, int32_t size);
void NVIC_SystemReset(void);
#endif
