/* Kernel settings of sim_kernel_test.c. Author: Mahad Faisal (2026) */
#ifndef SIM_KERNEL_TEST_CONFIG_H
#define SIM_KERNEL_TEST_CONFIG_H
#include <stdlib.h>
#define configUSE_PREEMPTION 1
#define configSUPPORT_STATIC_ALLOCATION 1
#define configSUPPORT_DYNAMIC_ALLOCATION 0
#define configKERNEL_PROVIDED_STATIC_MEMORY 1
#define configUSE_TICK_HOOK 0
#define configTICK_RATE_HZ 1000
#define configCPU_CLOCK_HZ 216000000
#define configMAX_PRIORITIES 8
#define configMINIMAL_STACK_SIZE 256
#define configTICK_TYPE_WIDTH_IN_BITS TICK_TYPE_WIDTH_32_BITS
#define configUSE_MUTEXES 1
#define configUSE_TASK_NOTIFICATIONS 1
#define configCHECK_FOR_STACK_OVERFLOW 0
#define INCLUDE_vTaskDelay 1
#define INCLUDE_xTaskDelayUntil 1
#define INCLUDE_vTaskSuspend 1
#define configASSERT(x) do { if(!(x)) abort(); } while(0)
#endif
