/* The Cortex instructions that the kernel's CMSIS layer and platform/health use, on a PC.
 * Interrupts arrive only between instructions that take time, see sim/kernel/sim_kernel.h.
 * Author: Mahad Faisal (2026) */
#ifndef RIG_CMSIS_COMPILER_H
#define RIG_CMSIS_COMPILER_H
#include <stdint.h>
#ifndef __STATIC_INLINE
#define __STATIC_INLINE static inline
#endif
#ifndef __WEAK
#define __WEAK __attribute__((weak))
#endif
#ifndef __NO_RETURN
#define __NO_RETURN __attribute__((noreturn))
#endif
/* Only osKernelGetSysTimerCount() reads it, which no task calls. */
typedef struct { uint32_t CTRL, LOAD, VAL; } rig_systick_t;
static rig_systick_t rig_systick;
#define SysTick (&rig_systick)
#define SysTick_CTRL_COUNTFLAG_Msk 0x10000u

static inline uint32_t __get_IPSR(void) { return 0u; }
static inline uint32_t __get_PRIMASK(void) { return 0u; }
static inline uint32_t __get_BASEPRI(void) { return 0u; }
static inline void __set_PRIMASK(uint32_t value) { (void)value; }
static inline void __disable_irq(void) { }
static inline void __enable_irq(void) { }
#endif
