/* Forced into every file of the ECU's PC program: Cortex instructions become nothing.
 * Peripheral registers are plain memory at their real addresses, see ecu_board.c.
 * Author: Mahad Faisal (2026) */
#ifndef SIM_ECU_FORCE_INCLUDE_H
#define SIM_ECU_FORCE_INCLUDE_H
__asm__(".macro dmb x\n.endm\n.macro dsb x\n.endm\n.macro isb x\n.endm\n.macro cpsid x\n.endm\n.macro cpsie x\n.endm\n.macro wfi\n.endm\n"
        ".macro mrs r, s\nmov $0, \\r\n.endm\n.macro msr s, r\n.endm\n");
#include "stm32f7xx_hal.h"
#undef NVIC_SystemReset
void ecu_board_reset(void);
#define NVIC_SystemReset ecu_board_reset
#endif
