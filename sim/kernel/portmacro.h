/* FreeRTOS port for a PC with simulated time, see sim_kernel.h. Author: Mahad Faisal (2026) */
#ifndef PORTMACRO_H
#define PORTMACRO_H
#include <stdint.h>

#define portCHAR char
#define portFLOAT float
#define portDOUBLE double
#define portLONG long
#define portSHORT short
#define portSTACK_TYPE uint32_t
#define portBASE_TYPE long
typedef portSTACK_TYPE StackType_t;
typedef long BaseType_t;
typedef unsigned long UBaseType_t;
typedef uint32_t TickType_t;
#define portMAX_DELAY ((TickType_t)0xffffffffUL)
#define portPOINTER_SIZE_TYPE uintptr_t
#define portTICK_TYPE_IS_ATOMIC 1
#define portSTACK_GROWTH (-1)
#define portTICK_PERIOD_MS ((TickType_t)1000 / configTICK_RATE_HZ)
#define portBYTE_ALIGNMENT 8

void vPortYield(void);
void vPortEnterCritical(void);
void vPortExitCritical(void);
BaseType_t xPortIsInsideInterrupt(void);
void vPortYieldTask(void);
#define portYIELD() vPortYieldTask()        /* taskYIELD() */
#define portYIELD_WITHIN_API() vPortYield() /* the kernel itself */
#define portEND_SWITCHING_ISR(x) do { if((x) != 0) vPortYield(); } while(0)
#define portYIELD_FROM_ISR(x) portEND_SWITCHING_ISR(x)
/* Interrupts arrive only where simulated time passes, so nothing has to be switched off. */
#define portSET_INTERRUPT_MASK_FROM_ISR() 0u
#define portCLEAR_INTERRUPT_MASK_FROM_ISR(x) ((void)(x))
#define portDISABLE_INTERRUPTS() ((void)0)
#define portENABLE_INTERRUPTS() ((void)0)
#define portENTER_CRITICAL() vPortEnterCritical()
#define portEXIT_CRITICAL() vPortExitCritical()
#define portTASK_FUNCTION_PROTO(f, p) void f(void *p)
#define portTASK_FUNCTION(f, p) void f(void *p)
#define portNOP()
#define portINLINE inline
#define portFORCE_INLINE inline
#endif
