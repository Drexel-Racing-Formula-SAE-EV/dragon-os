/**
 * @file canbus.c
 * @author Mahad Faisal* (current implementation, 2026)
 * @note First version by Cole Bardin (cab572@drexel.edu)
 * @brief
 * @version 0.1
 * @date 2023-04-24
 *
 * @copyright Copyright (c) 2023
 *
 */

#include <string.h>

#include "platform/boot/dfu_shared.h"
#include "drivers/canbus.h"
#include "drivers/ams_link/ams.h"
#include "drivers/cm200.h"
#include "FreeRTOS.h"
#include "task.h"

/* Exact ids first: FIFO0 holds only what torque depends on, the protected AMS messages
 * (0x680..0x68C) and the CM200. FIFO1 holds the rest, so a detail can never push out one of those:
 * everything else of the AMS (0x680..0x6FF), CM200 currents and flux (0x0A8) and modulation (0x0AD),
 * which only the raw log uses, and the requests of a laptop, app/values_table.h. The protected ids
 * are in the range too, but a list beats a range. Every place of a list is filled: an empty one
 * would let id 0 in. DER26-CAN-V4 has no 0x069 bulk telemetry. */
static const can_filter_t filters[] =
{
    CAN_FILTER_LIST(0u, AMS_ECU_STATUS_CANBUS_ID, AMS_ECU_ELECTRICAL_CANBUS_ID,
                    AMS_ECU_STATUS_CANBUS_ID, AMS_ECU_ELECTRICAL_CANBUS_ID),
    CAN_FILTER_LIST(0u, AMS_ECU_THERMAL_CANBUS_ID, AMS_ECU_HEALTH_CANBUS_ID,
                    AMS_ECU_CURRENT_DIAG_CANBUS_ID, DER26_POWER_DCL_ID),
    CAN_FILTER_LIST(0u, DER26_POWER_CCL_ID, DER26_POWER_SOH_ID,
                    DER26_POWER_ENVELOPE_ID, DER26_POWER_STRATEGY_ID),
    CAN_FILTER_LIST(0u, DER26_POWER_BINDINGS_ID, CM200_TEMPERATURES_1_CAN_ID,
                    CM200_TEMPERATURES_2_CAN_ID, CM200_TEMPERATURES_3_CAN_ID),
    CAN_FILTER_LIST(0u, CM200_MOTOR_POSITION_CAN_ID, CM200_CURRENT_CAN_ID,
                    CM200_VOLTAGE_CAN_ID, CM200_INTERNAL_STATES_CAN_ID),
    CAN_FILTER_LIST(0u, CM200_FAULTS_CAN_ID, CM200_TORQUE_TIMER_CAN_ID,
                    CM200_FIRMWARE_CAN_ID, CM200_TORQUE_CAP_CAN_ID),
    CAN_FILTER_LIST(0u, DER26_POWER_DCL_ID, AMS_ECU_FAST_CURRENT_CANBUS_ID,
                    CM200_INTERNAL_STATES_CAN_ID, DER26_POWER_CCL_ID),
    CAN_FILTER_RANGE(1u, 0x680u, 0x780u),
    CAN_FILTER_LIST(1u, 0x0A8u, 0x0ADu, CANBUS_REQUEST_ID, CANBUS_REQUEST_ID),
};

/* Reads of can_state() while the controller joins: about 1 ms. It needs 11 free bits, so on a
 * working bus one message at most. */
#define JOIN_READS 5000u

void canbus_device_init(canbus_t *dev, uint16_t kbps)
{
    if(dev == NULL)
    {
        return;
    }

    dev->kbps = kbps;
    dev->tx_dropped_count = 0u;
    dev->tx_replaced_count = 0u;
    dev->rx_accepted_count = 0u;
    dev->rx_ignored_count = 0u;
    dev->rx_malformed_count = 0u;
    dev->rx_remote_count = 0u;
    dev->feedback_tx_count = 0u;
    dev->feedback_tx_deferred_count = 0u;
    dev->feedback_tx_error_count = 0u;
    dev->feedback_last_tx_tick = 0u;
    dev->feedback_completed = dev->feedback_failed = 0u;
    dev->link_sent = false;
    memset(&dev->after, 0, sizeof(dev->after));
    dev->after.limit = CANBUS_AFTER_TORQUE_LIMIT;
    dev->commit_rejections = dev->last_rejection_tick = dev->last_rejection_reason = 0u;
    dev->tx_wait_count = 0u;
    dev->tx_wait_timeout_count = 0u;
    dev->tx_wait_last_cycles = 0u;
    dev->tx_wait_max_cycles = 0u;
    dev->tx_tag = 0u;
    dev->tx_kind = CANBUS_COMMAND;
    dev->tx_done.tag = 0u;
    dev->tx_complete_count = 0u;
    dev->torque_lost = 0u;
    dev->tx_abort_count = 0u;
    dev->tx_complete_timeout_count = 0u;
    dev->tx_outcome_uncertain_latched = false;
    dev->rx0_accepted_count = 0u;
    dev->rx1_frame_count = 0u;
    dev->filters_configured = false;
    dev->started = false;
    dev->tx_queue = xQueueCreateStatic(CANBUS_TX_QUEUE_LENGTH,
        sizeof(canbus_tx_request_t), dev->tx_queue_storage,
        &dev->tx_queue_control);
}

bool canbus_start(canbus_t *dev)
{
    if((dev == NULL) || (dev->tx_queue == NULL))
    {
        return false;
    }
    /* One try for each message: a torque command that waits gets old. */
    const can_config_t config = {
        .kbps = dev->kbps, .retry = false,
        .filter = filters, .filters = sizeof(filters) / sizeof(filters[0]),
        .send_events = true, .receive_events = 3u, .bus_off_events = true, .error_events = true,
    };
    can_done_t unknown[CAN_MAILBOXES];
    unsigned count = 0u;

    taskENTER_CRITICAL();
    dev->started = false;
    dev->after.open = false;
    dev->tx_done.tag = 0u;
    dev->filters_configured = can_tx_restart(&config, unknown, &count);
    taskEXIT_CRITICAL();
    if(!dev->filters_configured) return false;

    for(uint32_t i = 0u; can_state() != CAN_ON_BUS; i++)
    {
        if(i >= JOIN_READS) return false;
    }
    dev->tx_outcome_uncertain_latched = false;
    dev->started = true;
    return true;
}

HAL_StatusTypeDef canbus_queue_tx(canbus_t *dev, const canbus_tx_request_t *request)
{
    if((dev == NULL) || (request == NULL) || (dev->tx_queue == NULL))
    {
        return HAL_ERROR;
    }

    if(uxQueueMessagesWaiting(dev->tx_queue) != 0u)
    {
        dev->tx_replaced_count++;
    }

    /* This is a latest-value mailbox, not a FIFO.  A newer disable request
     * must replace an older positive-torque command that has not been sent. */
    if(xQueueOverwrite(dev->tx_queue, request) != pdPASS)
    {
        dev->tx_dropped_count++;
        return HAL_BUSY;
    }

    return HAL_OK;
}

HAL_StatusTypeDef canbus_wait_tx_ready(canbus_t *dev, uint32_t timeout_ms)
{
    uint32_t start;

    if(dev == NULL)
    {
        return HAL_ERROR;
    }

    /* HAL_GetTick() is intentionally used only as a coarse upper bound here.
     * Entry relative to the 1 ms tick means an N-ms request can expire almost
     * one tick early (for example, nominal 2 ms behaves approximately as
     * [1 ms, 2 ms)). That bias is fail-zero for CM200 torque commit. Do not
     * "tighten" this to 1 ms without target DWT evidence or the effective
     * interval becomes approximately [0 ms, 1 ms). The caller records DWT
     * wait duration so hardware tests quantify the actual duty/jitter. */
    start = HAL_GetTick();
    for(;;)
    {
        if(dev->tx_outcome_uncertain_latched)
        {
            return HAL_ERROR;
        }
        if(can_busy() == 0u)
        {
            return HAL_OK;
        }
        if((uint32_t)(HAL_GetTick() - start) >= timeout_ms)
        {
            return HAL_TIMEOUT;
        }
        taskYIELD();
    }
}

HAL_StatusTypeDef canbus_transmit_ready(canbus_t *dev,
                                        const canbus_packet_t *packet)
{
    return canbus_transmit_ready_tracked(dev, packet, NULL);
}

/* Caller: critical section, or the CAN interrupt. Never a second message while the result of the
 * one before is open: then it is always clear which command the inverter got. */
static HAL_StatusTypeDef load_locked(canbus_t *dev, const canbus_packet_t *packet, bool quiet)
{
    if(dev->tx_outcome_uncertain_latched) return HAL_ERROR;
    if(can_tx_waiting() != 0u) return HAL_BUSY;

    can_frame_t frame = { .id = packet->id, .dlc = DATALEN };
    memcpy(frame.data, packet->data, sizeof(frame.data));
    const uint32_t tag = (dev->tx_tag == UINT32_MAX) ? 1u : (dev->tx_tag + 1u);
    if(!can_tx_send(tag, &frame)) return HAL_BUSY;
    dev->tx_tag = tag;
    dev->tx_kind = (packet->id == AMS_ECU_DIAG_FEEDBACK_CAN_ID) ? CANBUS_FEEDBACK :
                   quiet ? CANBUS_QUIET :
                   (packet->id == DFU_CAN_ID_CLI_IN) ? CANBUS_LINK : CANBUS_COMMAND;
    return HAL_OK;
}

/* Does not wait, so that the caller can check the command once more after the wait for the message
 * before, and load it in the same critical section. */
HAL_StatusTypeDef canbus_transmit_ready_tracked(canbus_t *dev,
                                                const canbus_packet_t *packet,
                                                uint32_t *tag)
{
    if((dev == NULL) || (packet == NULL))
    {
        return HAL_ERROR;
    }
    taskENTER_CRITICAL();
    const HAL_StatusTypeDef status = load_locked(dev, packet, false);
    if((status == HAL_OK) && (tag != NULL)) *tag = dev->tx_tag;
    taskEXIT_CRITICAL();
    return status;
}

/* The chip counts failed messages, and from 128 on it is a CAN fault. */
static bool many_errors(void)
{
    const can_bus_errors_t now = can_bus_errors();
    return now.warning || now.passive || now.bus_off;
}

void canbus_after_torque_open(canbus_t *dev)
{
    taskENTER_CRITICAL();
    dev->after.count = dev->after.next = dev->after.taken = 0u;
    dev->after.open_ms = HAL_GetTick();
    dev->after.open = true;
    taskEXIT_CRITICAL();
}

void canbus_after_torque_close(canbus_t *dev)
{
    taskENTER_CRITICAL();
    if(dev->after.open)
    {
        dev->after.dropped += (uint32_t)(dev->after.count - dev->after.next);
        dev->after.open = false;
    }
    taskEXIT_CRITICAL();
}

static bool still_open(const canbus_after_torque_t *after)
{
    return after->open && ((uint32_t)(HAL_GetTick() - after->open_ms) < CANBUS_AFTER_TORQUE_MS);
}

HAL_StatusTypeDef canbus_send_after_torque(canbus_t *dev, const canbus_packet_t *packet, bool quiet)
{
    canbus_after_torque_t *after = &dev->after;
    if(quiet && many_errors()) return HAL_BUSY;

    HAL_StatusTypeDef status = HAL_BUSY;
    taskENTER_CRITICAL();
    if(still_open(after) && (after->taken < after->limit))
    {
        if(can_tx_waiting() == 0u)
        {
            status = load_locked(dev, packet, quiet);
        }
        else
        {
            after->waiting[after->count] = *packet;
            after->waiting_quiet[after->count] = quiet;
            after->count++;
            status = HAL_OK;
        }
        if(status == HAL_OK) after->taken++;
    }
    taskEXIT_CRITICAL();
    return status;
}

/* In the CAN interrupt, when the message before it is done. */
static void __attribute__((noinline)) load_next_isr(canbus_t *dev)
{
    canbus_after_torque_t *after = &dev->after;
    if(!still_open(after) || (after->next >= after->count) || (can_tx_waiting() != 0u))
    {
        return;
    }
    const uint8_t i = after->next++;
    if((after->waiting_quiet[i] && many_errors()) ||
       (load_locked(dev, &after->waiting[i], after->waiting_quiet[i]) != HAL_OK))
    {
        after->dropped += 1u + (uint32_t)(after->count - after->next);
        after->next = after->count;
    }
}

/* HAL_BUSY: no result yet. */
static HAL_StatusTypeDef take_result(canbus_t *dev, uint32_t tag)
{
    HAL_StatusTypeDef status = HAL_BUSY;
    taskENTER_CRITICAL();
    if(dev->tx_done.tag == tag)
    {
        status = (dev->tx_done.result == CAN_SENT) ? HAL_OK : HAL_ERROR;
        dev->tx_done.tag = 0u;
    }
    taskEXIT_CRITICAL();
    return status;
}

static HAL_StatusTypeDef wait_result(canbus_t *dev, uint32_t tag, uint32_t timeout_ms)
{
    const uint32_t start = HAL_GetTick();
    for(;;)
    {
        const HAL_StatusTypeDef status = take_result(dev, tag);
        if(status != HAL_BUSY) return status;
        if((uint32_t)(HAL_GetTick() - start) >= timeout_ms) return HAL_BUSY;
        osDelay(1u);
    }
}

HAL_StatusTypeDef canbus_wait_tx_complete(canbus_t *dev, uint32_t tag, uint32_t timeout_ms)
{
    if((dev == NULL) || (tag == 0u))
    {
        return HAL_ERROR;
    }
    HAL_StatusTypeDef status = wait_result(dev, tag, timeout_ms);
    if(status != HAL_BUSY) return status;

    if(dev->tx_complete_timeout_count != UINT32_MAX) dev->tx_complete_timeout_count++;
    /* Too late, but it can still get onto the bus while it is cancelled. Then the inverter has seen
     * its rolling counter, so wait a little longer for the real result. */
    can_tx_cancel(tag);
    status = wait_result(dev, tag, CANBUS_TX_ABORT_RECONCILE_MS);
    if(status != HAL_BUSY) return status;

    /* Now nobody can say if the inverter got it. A result that comes later does not help: the caller
     * has already kept the rolling counter. So send nothing more until the CAN task has started CAN
     * again with canbus_start(), at zero torque and with a fresh ready-to-drive. */
    dev->tx_outcome_uncertain_latched = true;
    return HAL_TIMEOUT;
}

static void count_up(volatile uint32_t *count)
{
    if(*count != UINT32_MAX) ++*count;
}

static void message_done_isr(canbus_t *dev, const can_done_t *done)
{
    const bool sent = done->result == CAN_SENT;
    switch(dev->tx_kind)
    {
    case CANBUS_FEEDBACK:
        count_up(sent ? &dev->feedback_completed : &dev->feedback_failed);
        break;
    case CANBUS_QUIET:
        if(sent) dev->after.quiet_sent++;
        else dev->after.quiet_lost++;
        break;
    case CANBUS_LINK:
        dev->link_sent = sent;
        break;
    case CANBUS_COMMAND:
    default:
        dev->tx_done.result = done->result;
        dev->tx_done.tag = done->tag;
        count_up(sent ? &dev->tx_complete_count : &dev->tx_abort_count);
        break;
    }
}

uint32_t canbus_error_code(const can_events_t *events, uint8_t type)
{
    uint32_t code = ((events->overrun & 1u) ? CANBUS_ERROR_RX0_FULL : 0u) |
                    ((events->overrun & 2u) ? CANBUS_ERROR_RX1_FULL : 0u);
    for(uint32_t i = 0u; ((events->lost | events->failed) >> i) != 0u; i++)
    {
        code |= ((((uint32_t)events->lost >> i) & 1u) << (11u + (2u * i))) |
                ((((uint32_t)events->failed >> i) & 1u) << (12u + (2u * i)));
    }
    if(events->error)
    {
        const can_bus_errors_t now = can_bus_errors();
        code |= (now.warning ? CANBUS_ERROR_WARNING : 0u) | (now.passive ? CANBUS_ERROR_PASSIVE : 0u) |
                (now.bus_off ? CANBUS_ERROR_BUS_OFF : 0u) | ((type != 0u) ? CANBUS_ERROR_TYPE(type) : 0u);
    }
    return code;
}

uint32_t canbus_events_isr(canbus_t *dev, const can_events_t *events, uint32_t error_code)
{
    can_done_t done[CAN_MAILBOXES];
    uint32_t report = error_code;
    bool next = false;
    const unsigned count = can_tx_results(events, done);
    for(unsigned i = 0u; i < count; i++)
    {
        const bool diagnostic = (dev->tx_kind == CANBUS_FEEDBACK) || (dev->tx_kind == CANBUS_QUIET);
        if(diagnostic) report &= ~CANBUS_ERROR_LOST;
        message_done_isr(dev, &done[i]);
        /* Sent, or lost its turn to a message with a higher priority: go on with the next one.
         * After any other error the bus gets no more than it must. */
        next = (done[i].result == CAN_SENT) ||
               ((done[i].result == CAN_LOST) && ((error_code & ~CANBUS_ERROR_LOST) == 0u));
    }
    if(next && dev->after.open) load_next_isr(dev);
    /* The result still comes, so the message stays ours until then. */
    if((error_code & CANBUS_ERROR_BUS_OFF) != 0u) can_tx_cancel(dev->tx_tag);
    return report;
}
