/* Shared by the canbus*.c files only. Author: Mahad Faisal* (2026) */
#ifndef DRIVERS_CAN_CANBUS_INTERNAL_H_
#define DRIVERS_CAN_CANBUS_INTERNAL_H_

#include <string.h>

#include "drivers/can/canbus.h"
#include "can/generated/ams_ecu_messages.h"
#include "app/app.h"
#include "app/update/can_dfu_app.h"
#include "drivers/charger.h"
#include "FreeRTOS.h"
#include "task.h"

#if AMS_HOST_TEST
#define CANBUS_ISR_ENTER_CRITICAL() ((UBaseType_t)0u)
#define CANBUS_ISR_EXIT_CRITICAL(mask) ((void)(mask))
#define CANBUS_ISR_TICK() osKernelGetTickCount()
#else
#define CANBUS_ISR_ENTER_CRITICAL() taskENTER_CRITICAL_FROM_ISR()
#define CANBUS_ISR_EXIT_CRITICAL(mask) taskEXIT_CRITICAL_FROM_ISR(mask)
#define CANBUS_ISR_TICK() ((uint32_t)xTaskGetTickCountFromISR())
#endif

extern app_data_t app;

/* canbus.c */
HAL_StatusTypeDef canbus_start(canbus_device_t *dev);
void canbus_note_joined(canbus_device_t *dev);
void canbus_note_irq_error(canbus_device_t *dev, const can_events_t *events);

/* canbus_tx.c */
HAL_StatusTypeDef canbus_abort_mailboxes(canbus_device_t *dev, uint32_t mask);
bool canbus_hardware_busoff(const canbus_device_t *dev);
void canbus_tx_reset_mailbox_metadata(canbus_device_t *dev);
bool canbus_tx_mailboxes_settled(const canbus_device_t *dev);
bool canbus_tx_note_recovered_for_sequence(canbus_device_t *dev, uint32_t sequence);

/* canbus_rx.c */
void canbus_receive_fifo0(canbus_device_t *dev);

#define CANBUS_ALL_MAILBOXES ((1u << CAN_MAILBOXES) - 1u)

static inline void canbus_memory_barrier(void)
{
#if AMS_HOST_TEST
    __asm__ volatile ("" ::: "memory");
#else
    __DMB();
#endif
}

static inline void canbus_increment_u32_sat(volatile uint32_t *value)
{
    if((value != NULL) && (*value != UINT32_MAX))
    {
        (*value)++;
    }
}

static inline void canbus_begin_settlement(canbus_device_t *dev)
{
    dev->tx_phase = CANBUS_TX_SETTLING;
}

static inline void canbus_add_u32_sat(volatile uint32_t *value, uint32_t amount)
{
    if(value == NULL)
    {
        return;
    }
    if(amount > (UINT32_MAX - *value))
    {
        *value = UINT32_MAX;
    }
    else
    {
        *value += amount;
    }
}

#endif
