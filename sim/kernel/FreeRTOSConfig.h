/* The board's own FreeRTOSConfig.h, with the two changes that a PC needs. It is the next one
 * on the include path. A build that must take it from elsewhere sets SIM_BOARD_CONFIG.
 * Author: Mahad Faisal (2026) */
#ifndef SIM_FREERTOS_CONFIG_H
#define SIM_FREERTOS_CONFIG_H
#ifdef SIM_BOARD_CONFIG
#include SIM_BOARD_CONFIG
#else
#include_next "FreeRTOSConfig.h"
#endif
#undef configUSE_IDLE_HOOK
#define configUSE_IDLE_HOOK 1           /* moves the simulated time on */
#undef configUSE_NEWLIB_REENTRANT
#define configUSE_NEWLIB_REENTRANT 0    /* a PC has another C library */
#endif
