/**
 * @file canbus.c
 * @author Mahad Faisal* (current implementation, 2026)
 * @note First version by Cole Bardin (cab572@drexel.edu)
 * @brief CAN start-up, receive filters and the error interrupt. Sending: canbus_tx.c, receiving:
 *        canbus_rx.c, faults and bus-off recovery: canbus_errors.c
 */
#include "drivers/can/canbus_internal.h"
#include "platform/link/values.h"

/* Keep bank positions fixed even in builds that use fewer filters. */
static const can_filter_t filters[] =
{
    CAN_FILTER_EXT(0u, CHARGER_RX_ID),
#if AMS_ENABLE_HIL_CAN
    CAN_FILTER_LIST(0u, AMS_HIL_CAN_ID_MEAS, AMS_HIL_CAN_ID_TRUTH,
                    AMS_HIL_CAN_ID_SUMMARY, AMS_HIL_CAN_ID_CELL_SAMPLE),
    CAN_FILTER_LIST(0u, AMS_HIL_CAN_ID_TEMP_SAMPLE, AMS_HIL_CAN_ID_TEMP_SAMPLE,
                    AMS_HIL_CAN_ID_TEMP_SAMPLE, AMS_HIL_CAN_ID_TEMP_SAMPLE),
#else
    { .disabled = true },
    { .disabled = true },
#endif
#if AMS_ENABLE_MISSION_CAN
    CAN_FILTER_LIST(0u, AMS_MISSION_CAN_REQUEST_ID, AMS_MISSION_CAN_REQUEST_ID,
                    AMS_MISSION_CAN_REQUEST_ID, AMS_MISSION_CAN_REQUEST_ID),
#else
    { .disabled = true },
#endif
#if AMS_CHARGER_ONLY_BUILD
    { .disabled = true },
    { .disabled = true },
#else
#if AMS_CAN_BOOT
    CAN_FILTER_LIST(0u, CAN_ID_ECU_FEEDBACK, CAN_ID_ECU_FEEDBACK,
                    CAN_DFU_CLI_ID, CAN_DFU_CMD_ID),
#else
    CAN_FILTER_LIST(0u, CAN_ID_ECU_FEEDBACK, CAN_ID_ECU_FEEDBACK,
                    CAN_ID_ECU_FEEDBACK, CAN_ID_ECU_FEEDBACK),
#endif
    CAN_FILTER_LIST(1u, DER_ID_TO_AMS, DER_ID_TO_AMS, DER_ID_TO_AMS, DER_ID_TO_AMS),
#endif
};

static const can_config_t config = {
    .kbps = DER26_CAN_BITRATE_KBPS,
    .retry = true,
    .filter = filters,
    .filters = sizeof(filters) / sizeof(filters[0]),
    .send_events = true,
    .receive_events = 1u,   /* FIFO1 is polled by the values service. */
    .bus_off_events = true,
};

#define CANBUS_JOIN_TIMEOUT_MS 10u

HAL_StatusTypeDef canbus_device_init(canbus_device_t *dev)
{
    if(dev == NULL)
    {
        return HAL_ERROR;
    }

    dev->initialized = false;
    memset(&dev->rx_packet, 0, sizeof(dev->rx_packet));
    ams_can_tx_scheduler_init(&dev->tx_scheduler);
    memset(&dev->tx_builder, 0, sizeof(dev->tx_builder));
    canbus_tx_reset_mailbox_metadata(dev);
    dev->tx_pump_busy = false;
    dev->tx_results_held = false;
    dev->tx_kick_pending = false;
    dev->tx_phase = CANBUS_TX_RUNNING;
    dev->settlement_timed = false;
    dev->tx_stall_count = 0u;
    dev->tx_settlement_timeout_count = 0u;
    dev->tx_max_residence_ms = 0u;
    dev->tx_authority_expiry_count = 0u;
    dev->tx_latched_inhibit = false;
    dev->error_isr_pending = false;
    dev->error_isr_code = HAL_CAN_ERROR_NONE;
    dev->busoff_event_sequence = 0u;
    dev->busoff_event_consumed_sequence = 0u;
    dev->busoff_event_pending = false;
    dev->busoff_event_tick = 0u;
    dev->busoff_event_state = (uint8_t)STATE_NULL;
    for(uint8_t i = 0u; i < CANBUS_BUSOFF_WINDOW_SLOTS; i++)
    {
        dev->busoff_recent_ticks[i] = 0u;
    }
    dev->tx_generation_counter = 0u;
    dev->tx_hal_load_error_count = 0u;
    dev->tx_hal_load_error_reported = 0u;
    dev->tx_hal_load_error_critical_count = 0u;
    dev->tx_hal_load_error_critical_reported = 0u;
    dev->tx_hal_load_error_protected_count = 0u;
    dev->tx_hal_load_error_protected_reported = 0u;
    dev->tx_hal_load_error_detail_count = 0u;
    dev->tx_hal_load_error_detail_reported = 0u;
    dev->tx_charger_normal_load_error_count = 0u;
    dev->tx_charger_normal_load_error_reported = 0u;
    dev->tx_charger_shutdown_load_error_count = 0u;
    dev->tx_charger_shutdown_load_error_reported = 0u;
    dev->tx_last_hal_load_error_source_tag = CANBUS_TX_TAG_NONE;
    dev->tx_last_hal_load_error_class = AMS_CAN_TX_CLASS_DETAIL;
    dev->tx_complete_count = 0u;
    dev->tx_abort_request_count = 0u;
    dev->tx_abort_complete_count = 0u;
    dev->tx_abort_race_complete_count = 0u;
    dev->tx_abort_request_fail_count = 0u;
    dev->tx_unexpected_callback_count = 0u;
    dev->tx_pump_kick_count = 0u;
    dev->tx_pump_deferred_kick_count = 0u;
    dev->tx_irq_mask_error_count = 0u;
    dev->tx_irq_mask_error_reported = 0u;
    dev->tx_build_overflow_count = 0u;
    dev->tx_build_detail_overflow_count = 0u;
    dev->tx_build_class_reject_count = 0u;
    dev->tx_build_commit_reject_count = 0u;
    dev->tx_recovery_epoch_count = 0u;
    dev->busoff_window_start_tick = 0u;
    dev->busoff_window_count = 0u;
    memset(dev->rx_queue, 0, sizeof(dev->rx_queue));
    dev->rx_queue_head = 0u;
    dev->rx_queue_tail = 0u;
    dev->rx_queue_high_water = 0u;
    dev->rx_isr_count = 0u;
    dev->rx_processed_count = 0u;
    dev->rx_filtered_count = 0u;
    dev->rx_remote_reject_count = 0u;
    dev->rx_malformed_count = 0u;
    dev->rx_fifo_overrun_count = 0u;
    dev->values_rx_overruns = 0u;
    dev->rx_queue_drop_count = 0u;
    dev->rx_hal_error_count = 0u;
    dev->rx_feedback_count = 0u;
    dev->rx_queue_drop_reported = 0u;
    dev->rx_hal_error_reported = 0u;
    dev->rx_fifo_overrun_reported = 0u;
    dev->ecu_feedback_version = 0u;
    dev->ecu_feedback_protected_sequence = 0u;
    dev->ecu_feedback_snapshot_sequence = 0u;
    dev->ecu_feedback_flags = 0u;
    dev->ecu_feedback_rx_diag = 0u;
    dev->ecu_feedback_uptime_counter = 0u;
    dev->ecu_feedback_last_tick = 0u;
    dev->init_status = HAL_ERROR;
    dev->start_status = HAL_ERROR;
    dev->notification_status = HAL_ERROR;
    dev->started = false;
    dev->notification_active = false;

    canbus_memory_barrier();
    dev->initialized = true;
    return canbus_start(dev);
}

void canbus_note_joined(canbus_device_t *dev)
{
    dev->started = true;
    dev->start_status = HAL_OK;
    dev->init_status = HAL_OK;
}

HAL_StatusTypeDef canbus_start(canbus_device_t *dev)
{
    taskENTER_CRITICAL();
    dev->started = false;
    dev->start_status = HAL_ERROR;
    dev->init_status = HAL_ERROR;
    dev->notification_active = can_start(&config);
    dev->notification_status = dev->notification_active ? HAL_OK : HAL_ERROR;
    dev->tx_results_held = false;
    taskEXIT_CRITICAL();
    if(!dev->notification_active) return HAL_ERROR;

    /* Keep the original start timeout; a later poll can finish the join. */
    const uint32_t start_tick = HAL_GetTick();
    while(can_state() == CAN_JOINING)
    {
        if((uint32_t)(HAL_GetTick() - start_tick) > CANBUS_JOIN_TIMEOUT_MS)
        {
            return HAL_ERROR;
        }
    }

    canbus_note_joined(dev);
    return HAL_OK;
}

const char *canbus_error_str(uint32_t err)
{
    if(err == HAL_CAN_ERROR_NONE) return "none";
    if((err & HAL_CAN_ERROR_BOF) != 0u) return "bus_off";
    if((err & HAL_CAN_ERROR_EPV) != 0u) return "error_passive";
    if((err & HAL_CAN_ERROR_EWG) != 0u) return "error_warning";
    if((err & HAL_CAN_ERROR_ACK) != 0u) return "ack";
    if((err & HAL_CAN_ERROR_CRC) != 0u) return "crc";
    if((err & HAL_CAN_ERROR_RX_FOV0) != 0u) return "rx_fifo0_overrun";
    if((err & HAL_CAN_ERROR_TIMEOUT) != 0u) return "timeout";
    if((err & HAL_CAN_ERROR_NOT_STARTED) != 0u) return "not_started";
    if((err & HAL_CAN_ERROR_NOT_READY) != 0u) return "not_ready";
    return "other";
}

void canbus_note_irq_error(canbus_device_t *dev, const can_events_t *events)
{
    uint32_t error = HAL_CAN_ERROR_NONE;
    if(events->error)
    {
        /* BOFF is the only enabled source of ERRI. ABOM may already have
         * cleared the hardware BOFF status by the time the interrupt runs. */
        canbus_record_busoff_event(dev, &app, CANBUS_ISR_TICK(),
                                   (uint8_t)app.state);
        error |= HAL_CAN_ERROR_BOF;
    }
    if((events->overrun & 1u) != 0u)
    {
        canbus_increment_u32_sat(&dev->rx_fifo_overrun_count);
        error |= HAL_CAN_ERROR_RX_FOV0;
    }
    if((events->overrun & 2u) != 0u)
    {
        canbus_increment_u32_sat(&dev->values_rx_overruns);
    }
    for(unsigned i = 0u; i < CAN_MAILBOXES; i++)
    {
        if((events->lost & (1u << i)) != 0u)
        {
            error |= HAL_CAN_ERROR_TX_ALST0 << (2u * i);
        }
        if((events->failed & (1u << i)) != 0u)
        {
            error |= HAL_CAN_ERROR_TX_TERR0 << (2u * i);
        }
    }
    if(error != HAL_CAN_ERROR_NONE)
    {
        dev->error_isr_code |= error;
        dev->error_isr_pending = true;
    }
}
