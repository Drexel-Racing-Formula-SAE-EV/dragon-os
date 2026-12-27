/**
 * @file canbus_tx.c
 * @author Mahad Faisal* (current implementation, 2026)
 * @note First version by Cole Bardin (cab572@drexel.edu)
 * @brief Sending: building messages, the three mailboxes and their interrupts
 */
#include "drivers/can/canbus_internal.h"

static void canbus_note_hal_load_error_locked(canbus_device_t *dev,
                                               const ams_can_tx_frame_t *frame)
{
    if((dev == NULL) || (frame == NULL))
    {
        return;
    }

    canbus_increment_u32_sat(&dev->tx_hal_load_error_count);
    switch(frame->tx_class)
    {
    case AMS_CAN_TX_CLASS_CRITICAL:
        canbus_increment_u32_sat(&dev->tx_hal_load_error_critical_count);
        break;
    case AMS_CAN_TX_CLASS_PROTECTED_REQUIRED:
    case AMS_CAN_TX_CLASS_PROTECTED_ADVISORY:
        canbus_increment_u32_sat(&dev->tx_hal_load_error_protected_count);
        break;
    case AMS_CAN_TX_CLASS_DETAIL:
    default:
        canbus_increment_u32_sat(&dev->tx_hal_load_error_detail_count);
        break;
    }

    if(frame->source_tag == CANBUS_TX_TAG_CHARGER_NORMAL)
    {
        canbus_increment_u32_sat(&dev->tx_charger_normal_load_error_count);
    }
    else if(frame->source_tag == CANBUS_TX_TAG_CHARGER_SHUTDOWN)
    {
        canbus_increment_u32_sat(&dev->tx_charger_shutdown_load_error_count);
    }

    dev->tx_last_hal_load_error_source_tag = frame->source_tag;
    dev->tx_last_hal_load_error_class = frame->tx_class;
    /* Preserve recovery intent when other controller errors share this poll. */
    canbus_begin_settlement(dev);
}



static void canbus_tx_note_charger_complete_from_isr(
    const canbus_tx_mailbox_meta_t *meta);
static void canbus_tx_abort_stale(canbus_device_t *dev);

static ams_can_tx_class_t canbus_classify_frame(uint32_t ide, uint32_t id)
{
    if(ide == CAN_ID_EXT)
    {
        return AMS_CAN_TX_CLASS_CRITICAL;
    }
    if((id >= CAN_ID_STATUS) &&
       (id <= CAN_ID_ENVELOPE))
    {
        return AMS_CAN_TX_CLASS_PROTECTED_REQUIRED;
    }
    if((id >= CAN_ID_STRATEGY) &&
       (id <= CAN_ID_CURRENT_SOURCE))
    {
        return AMS_CAN_TX_CLASS_PROTECTED_ADVISORY;
    }
    return AMS_CAN_TX_CLASS_DETAIL;
}

uint32_t canbus_tx_next_generation(canbus_device_t *dev)
{
    if(dev == NULL)
    {
        return 0u;
    }
    dev->tx_generation_counter++;
    if(dev->tx_generation_counter == 0u)
    {
        dev->tx_generation_counter = 1u;
    }
    return dev->tx_generation_counter;
}

HAL_StatusTypeDef canbus_tx_build_begin(canbus_device_t *dev,
                                        canbus_tx_build_kind_t kind,
                                        uint32_t generation,
                                        uint32_t publish_tick,
                                        uint16_t source_tag)
{
    if((dev == NULL) || (kind == CANBUS_TX_BUILD_NONE) ||
       dev->tx_builder.active)
    {
        return HAL_ERROR;
    }

    memset(&dev->tx_builder, 0, sizeof(dev->tx_builder));
    dev->tx_builder.controller_epoch = dev->tx_scheduler.controller_epoch;
    dev->tx_builder.active = true;
    dev->tx_builder.kind = kind;
    dev->tx_builder.generation = generation;
    dev->tx_builder.publish_tick = publish_tick;
    dev->tx_builder.source_tag = source_tag;
    return HAL_OK;
}

HAL_StatusTypeDef canbus_tx_build_append(canbus_device_t *dev,
                                         uint32_t ide,
                                         uint32_t id,
                                         const uint8_t payload[8])
{
    ams_can_tx_frame_t *frame;
    ams_can_tx_class_t tx_class;

    if((dev == NULL) || (payload == NULL) || !dev->tx_builder.active)
    {
        return HAL_ERROR;
    }

    uint16_t build_limit = CANBUS_TX_BUILD_MAX_FRAMES;
    if(dev->tx_builder.kind == CANBUS_TX_BUILD_CRITICAL)
    {
        build_limit = AMS_CAN_TX_CRITICAL_MAX_FRAMES;
    }
    else if(dev->tx_builder.kind == CANBUS_TX_BUILD_PROTECTED)
    {
        build_limit = AMS_CAN_TX_PROTECTED_MAX_FRAMES;
    }

    if(dev->tx_builder.frame_count >= build_limit)
    {
        canbus_increment_u32_sat(&dev->tx_build_overflow_count);
        if((dev->tx_builder.kind == CANBUS_TX_BUILD_DETAIL) ||
           (dev->tx_builder.kind == CANBUS_TX_BUILD_TUNING))
        {
            canbus_increment_u32_sat(&dev->tx_build_detail_overflow_count);
        }
        return HAL_ERROR;
    }

    tx_class = canbus_classify_frame(ide, id);
    if(((dev->tx_builder.kind == CANBUS_TX_BUILD_CRITICAL) &&
        (tx_class != AMS_CAN_TX_CLASS_CRITICAL)) ||
       ((dev->tx_builder.kind == CANBUS_TX_BUILD_PROTECTED) &&
        (tx_class != AMS_CAN_TX_CLASS_PROTECTED_REQUIRED) &&
        (tx_class != AMS_CAN_TX_CLASS_PROTECTED_ADVISORY)) ||
       (((dev->tx_builder.kind == CANBUS_TX_BUILD_DETAIL) ||
         (dev->tx_builder.kind == CANBUS_TX_BUILD_TUNING)) &&
        (tx_class != AMS_CAN_TX_CLASS_DETAIL)))
    {
        canbus_increment_u32_sat(&dev->tx_build_class_reject_count);
        return HAL_ERROR;
    }

    ams_can_tx_detail_generation_t *slot =
        &dev->tx_scheduler.detail[dev->tx_scheduler.staging_slot];
    slot->state[dev->tx_builder.frame_count] = AMS_CAN_TX_FRAME_PENDING;
    frame = &slot->frames[dev->tx_builder.frame_count++];
    memset(frame, 0, sizeof(*frame));
    frame->id = id;
    frame->ide = ide;
    frame->dlc = DATALEN;
    frame->tx_class = tx_class;
    frame->source_tag = dev->tx_builder.source_tag;
    frame->request_id = dev->tx_builder.request_id;
    memcpy(frame->data, payload, DATALEN);
    return HAL_OK;
}

void canbus_tx_build_cancel(canbus_device_t *dev)
{
    if(dev != NULL)
    {
        memset(&dev->tx_builder, 0, sizeof(dev->tx_builder));
    }
}

static bool canbus_tx_claim_task(canbus_device_t *dev)
{
    bool claimed = false;
    taskENTER_CRITICAL();
    canbus_increment_u32_sat(&dev->tx_pump_kick_count);
    if(dev->tx_pump_busy)
    {
        dev->tx_kick_pending = true;
        canbus_increment_u32_sat(&dev->tx_pump_deferred_kick_count);
    }
    else
    {
        dev->tx_pump_busy = true;
        claimed = true;
    }
    taskEXIT_CRITICAL();
    return claimed;
}

static bool canbus_tx_claim_isr(canbus_device_t *dev)
{
    bool claimed = false;
    UBaseType_t mask = CANBUS_ISR_ENTER_CRITICAL();
    canbus_increment_u32_sat(&dev->tx_pump_kick_count);
    if(dev->tx_pump_busy)
    {
        dev->tx_kick_pending = true;
        canbus_increment_u32_sat(&dev->tx_pump_deferred_kick_count);
    }
    else
    {
        dev->tx_pump_busy = true;
        claimed = true;
    }
    CANBUS_ISR_EXIT_CRITICAL(mask);
    return claimed;
}

static bool canbus_tx_release_or_reloop_task(canbus_device_t *dev)
{
    bool reloop;
    taskENTER_CRITICAL();
    reloop = dev->tx_kick_pending;
    if(reloop)
    {
        dev->tx_kick_pending = false;
    }
    else
    {
        dev->tx_pump_busy = false;
    }
    taskEXIT_CRITICAL();
    return reloop;
}

static bool canbus_tx_release_or_reloop_isr(canbus_device_t *dev)
{
    bool reloop;
    UBaseType_t mask = CANBUS_ISR_ENTER_CRITICAL();
    reloop = dev->tx_kick_pending;
    if(reloop)
    {
        dev->tx_kick_pending = false;
    }
    else
    {
        dev->tx_pump_busy = false;
    }
    CANBUS_ISR_EXIT_CRITICAL(mask);
    return reloop;
}

static void canbus_tx_hold_results(canbus_device_t *dev, bool hold)
{
    dev->tx_results_held = hold;
    can_hold_results(hold);
}

HAL_StatusTypeDef canbus_abort_mailboxes(canbus_device_t *dev, uint32_t mask)
{
    if(!dev->initialized || !dev->notification_active ||
       mask == 0u || (mask & ~CANBUS_ALL_MAILBOXES) != 0u)
    {
        return HAL_ERROR;
    }
    can_cancel((uint8_t)mask);
    return HAL_OK;
}

bool canbus_hardware_busoff(const canbus_device_t *dev)
{
    return dev->notification_active && (can_state() == CAN_BUS_OFF);
}

/* A free mailbox has no scheduler owner and no controller result awaiting dispatch. */
static HAL_StatusTypeDef canbus_tx_add_owned(canbus_device_t *dev,
                                            const ams_can_tx_frame_t *frame,
                                            uint8_t *index)
{
    if(!dev->started || !dev->notification_active || frame->dlc > DATALEN)
    {
        return HAL_ERROR;
    }
    if(dev->tx_phase != CANBUS_TX_RUNNING || can_state() != CAN_ON_BUS)
    {
        return HAL_BUSY;
    }

    can_frame_t wire = {
        .id = frame->id, .dlc = frame->dlc, .ext = frame->ide == CAN_ID_EXT,
    };
    memcpy(wire.data, frame->data, sizeof(wire.data));
    const uint8_t busy = can_busy();
    for(uint8_t i = 0u; i < CAN_MAILBOXES; i++)
    {
        const uint8_t bit = (uint8_t)(1u << i);
        if(dev->tx_mailbox_meta[i].state != CANBUS_TX_MB_FREE || (busy & bit) != 0u)
        {
            continue;
        }
        if(!can_send(i, &wire))
        {
            return (can_busy() & bit) != 0u ? HAL_BUSY : HAL_ERROR;
        }
        *index = i;
        return HAL_OK;
    }
    return HAL_BUSY;
}

static void canbus_charger_fail_safe_at_load(ams_can_tx_frame_t *frame)
{
    if((frame == NULL) ||
       (frame->source_tag != CANBUS_TX_TAG_CHARGER_NORMAL &&
        frame->source_tag != CANBUS_TX_TAG_CHARGER_SHUTDOWN))
    {
        return;
    }

    /* A charger enable decision is built in task context, but the higher-
     * priority safety supervisor can change state after the scheduler commit
     * and before the frame reaches bxCAN. Revalidate at the actual hardware
     * load boundary. State transitions and BMS fail-low updates are serialized
     * with this check by the task critical section below; ISR pump execution
     * cannot be preempted by a task.
     *
     * An already-loaded frame can still win the unavoidable hardware abort/
     * transmit race, which is why state exit also sends the repeated zero-
     * demand shutdown burst. This guard prevents software from loading a new
     * stale enable after the transition has become visible. */
    if(frame->source_tag == CANBUS_TX_TAG_CHARGER_SHUTDOWN ||
       frame->data[4] != CHARGER_CMD_ENABLE ||
       (((uint32_t)frame->data[0] << 8) | frame->data[1]) > CHARGE_MAX_VOLTAGE_DECIV ||
       (((uint32_t)frame->data[2] << 8) | frame->data[3]) > CHARGE_MAX_CURRENT_DECIA ||
       app.voltage_usable_cell_count != AMS_PACK_SERIES_CELLS ||
       AMS_VEHICLE_ONLY_BUILD || !AMS_PROFILE_BMS_RUNTIME_AUTHORITY_ALLOWED ||
       (app.state != STATE_CHARGE) || !app.bms_state ||
       app.hard_fault || app.state_transition_in_progress ||
       app.bms_output_inhibit || app.can_authority_refresh_pending ||
       app.task_heartbeat_fault || app.fuse_fault || app.adbms_diag_fault ||
       !app.imd_valid || !app.imd_ok || app.imd_fault ||
       !charger_rx_fresh(&app.board.charger, osKernelGetTickCount()) ||
       charger_status_inhibit(&app.board.charger) ||
       !AMS_CHARGE_OWC_OK(&app) ||
#if AMS_BUILD_PROFILE == AMS_PROFILE_CHARGE_REVIEW
       !app.charger_output_enabled || !app.board.charger.charge_ready_seen ||
       !ams_charge_voltage_fresh(&app, osKernelGetTickCount()) ||
       !ams_charge_current_fresh(&app, osKernelGetTickCount()) ||
#endif
       !app.voltage_valid || app.voltage_fault || app.charge_voltage_stop ||
       !ams_temperature_authority_fresh(&app, osKernelGetTickCount()) ||
       app.temp_charge_stop ||
       !app.current_valid || app.current_fault ||
       app.charger_fault ||
       app.board.charger.shutdown_pending || app.board.charger.tx_fail)
    {
        frame->data[0] = 0u;
        frame->data[1] = 0u;
        frame->data[2] = 0u;
        frame->data[3] = 0u;
        frame->data[4] = CHARGER_CMD_DISABLE;
    }
}

/* Mailbox ownership exclusion also protects this copy of the guarded frame. */
static void canbus_record_charger_mailbox(const canbus_device_t *dev,
                                         const ams_can_tx_frame_t *frame,
                                         uint32_t tick)
{
    if(dev != &app.board.canbus ||
       (frame->source_tag != CANBUS_TX_TAG_CHARGER_NORMAL &&
        frame->source_tag != CANBUS_TX_TAG_CHARGER_SHUTDOWN))
        return;

    app.board.charger.mailbox_sample = (charger_mailbox_sample_t){
        .tick = tick,
        .controller_epoch = dev->tx_scheduler.controller_epoch,
        .voltage_deciv = (uint16_t)(((uint16_t)frame->data[0] << 8) | frame->data[1]),
        .current_decia = (uint16_t)(((uint16_t)frame->data[2] << 8) | frame->data[3]),
        .command = frame->data[4],
        .valid = true,
    };
}

static bool canbus_tx_load_reserved_locked(canbus_device_t *dev,
                                           const ams_can_tx_token_t *token,
                                           const ams_can_tx_frame_t *frame,
                                           uint32_t loaded_tick)
{
    ams_can_tx_frame_t load_frame = *frame;
    uint8_t index = 0u;

    /* Keep charger-authority revalidation and the mailbox write together,
     * so a supervisor task cannot leave CHARGE between the two. */
    canbus_charger_fail_safe_at_load(&load_frame);
    HAL_StatusTypeDef status = canbus_tx_add_owned(dev, &load_frame, &index);
    if(status != HAL_OK)
    {
        ams_can_tx_load_failed(&dev->tx_scheduler, token);
        if(status != HAL_BUSY) canbus_note_hal_load_error_locked(dev, frame);
        return false;
    }

    if(token->controller_epoch != dev->tx_scheduler.controller_epoch)
    {
        /* A changed epoch must not leave an unowned hardware request alive. */
        (void)canbus_abort_mailboxes(dev, 1u << index);
        canbus_begin_settlement(dev);
        return false;
    }

    canbus_tx_mailbox_meta_t *const meta = &dev->tx_mailbox_meta[index];
    *meta = (canbus_tx_mailbox_meta_t){
        .state = CANBUS_TX_MB_RESERVED,
        .token = *token,
        .can_id = frame->id,
        .loaded_tick = loaded_tick,
        .tx_class = frame->tx_class,
        .source_tag = frame->source_tag,
        .request_id = frame->request_id,
        .controller_epoch = dev->tx_scheduler.controller_epoch,
    };
    ams_can_tx_mark_loaded(&dev->tx_scheduler, token);
    canbus_record_charger_mailbox(dev, &load_frame, loaded_tick);
    meta->state = CANBUS_TX_MB_LOADED;

    if(dev->tx_phase != CANBUS_TX_RUNNING ||
       ams_can_tx_token_requires_abort(&dev->tx_scheduler, token))
    {
        meta->state = CANBUS_TX_MB_ABORT_REQUESTED;
        ams_can_tx_mark_abort_requested(&dev->tx_scheduler, token);
        canbus_increment_u32_sat(&dev->tx_abort_request_count);
        if(canbus_abort_mailboxes(dev, 1u << index) != HAL_OK)
        {
            meta->state = CANBUS_TX_MB_LOADED;
            ams_can_tx_mark_abort_failed(&dev->tx_scheduler, token);
            canbus_increment_u32_sat(&dev->tx_abort_request_fail_count);
        }
    }
    return true;
}

static bool canbus_tx_load_reserved(canbus_device_t *dev,
                                    bool from_isr,
                                    const ams_can_tx_token_t *token,
                                    const ams_can_tx_frame_t *frame)
{
    bool loaded;
    /* TX results stay pending until mailbox ownership is committed. */
    if(from_isr)
    {
        UBaseType_t mask = CANBUS_ISR_ENTER_CRITICAL();
        canbus_tx_hold_results(dev, true);
        loaded = canbus_tx_load_reserved_locked(dev, token, frame, CANBUS_ISR_TICK());
        canbus_tx_hold_results(dev, false);
        CANBUS_ISR_EXIT_CRITICAL(mask);
    }
    else
    {
        taskENTER_CRITICAL();
        canbus_tx_hold_results(dev, true);
        loaded = canbus_tx_load_reserved_locked(dev, token, frame, osKernelGetTickCount());
        canbus_tx_hold_results(dev, false);
        taskEXIT_CRITICAL();
    }
    return loaded;
}

static void canbus_tx_pump_owned(canbus_device_t *dev, bool from_isr)
{
    for(;;)
    {
        while(dev->started && dev->notification_active &&
              dev->tx_phase == CANBUS_TX_RUNNING && !dev->tx_latched_inhibit &&
              (can_state() == CAN_ON_BUS) && (can_busy() != CANBUS_ALL_MAILBOXES))
        {
            ams_can_tx_token_t token;
            ams_can_tx_frame_t frame;
            bool have_frame;

            if(from_isr)
            {
                UBaseType_t mask = CANBUS_ISR_ENTER_CRITICAL();
                have_frame = ams_can_tx_reserve_next(&dev->tx_scheduler,
                                                     &token, &frame);
                CANBUS_ISR_EXIT_CRITICAL(mask);
            }
            else
            {
                taskENTER_CRITICAL();
                have_frame = ams_can_tx_reserve_next(&dev->tx_scheduler,
                                                     &token, &frame);
                taskEXIT_CRITICAL();
            }
            if(!have_frame)
            {
                break;
            }

            if(!canbus_tx_load_reserved(dev, from_isr, &token, &frame))
            {
                /* Source remains PENDING on ordinary load failure. Avoid
                 * spinning inside one task/ISR invocation; a later kick or
                 * controller recovery will retry the newest state. */
                break;
            }
        }

        if(from_isr)
        {
            if(!canbus_tx_release_or_reloop_isr(dev))
            {
                break;
            }
        }
        else if(!canbus_tx_release_or_reloop_task(dev))
        {
            break;
        }
    }
}

void canbus_tx_kick(canbus_device_t *dev)
{
    if((dev == NULL) || !dev->initialized)
    {
        return;
    }
    /* The transmitter has one owner at a time and its interrupt is masked while
     * a mailbox is loaded. A task preempted in here would stop every AMS frame
     * until it ran again, so load the (at most three) mailboxes in one go. */
    taskENTER_CRITICAL();
    if(canbus_tx_claim_task(dev))
    {
        canbus_tx_pump_owned(dev, false);
    }
    taskEXIT_CRITICAL();
}

/* Newest-value-wins send for one periodic frame. Ignored until the CAN task has
 * started the controller, so a higher-priority task may call it at any time. */
bool canbus_tx_fast(canbus_device_t *dev, uint32_t id, const uint8_t data[8])
{
    if((dev == NULL) || !dev->started)
    {
        return false;
    }
    taskENTER_CRITICAL();
    const bool queued = ams_can_tx_push_fast(&dev->tx_scheduler, id, data);
    taskEXIT_CRITICAL();
    if(queued)
    {
        canbus_tx_kick(dev);
    }
    return queued;
}

bool canbus_tx_aux(canbus_device_t *dev, uint32_t id, const uint8_t data[8])
{
    if(dev == NULL)
    {
        return false;
    }
    taskENTER_CRITICAL();
    const bool queued = ams_can_tx_push_aux(&dev->tx_scheduler, id, data);
    taskEXIT_CRITICAL();
    /* For the log. A frame that leaves in between makes it one too small. */
    const uint16_t waits = (uint16_t)((dev->tx_scheduler.aux_head + AMS_CAN_TX_AUX_DEPTH -
                                       dev->tx_scheduler.aux_tail) % AMS_CAN_TX_AUX_DEPTH);
    if(waits > dev->tx_aux_most) dev->tx_aux_most = waits;
    if(!queued) dev->tx_aux_full_count++;
    if(queued)
    {
        canbus_tx_kick(dev);
    }
    return queued;
}

static void canbus_tx_kick_from_isr(canbus_device_t *dev)
{
    if((dev == NULL) || !dev->initialized)
    {
        return;
    }
    if(canbus_tx_claim_isr(dev))
    {
        canbus_tx_pump_owned(dev, true);
    }
}

HAL_StatusTypeDef canbus_tx_build_commit(canbus_device_t *dev,
                                         uint16_t required_count)
{
    bool ok = false;
    uint32_t stale_generation = 0u;

    if((dev == NULL) || !dev->tx_builder.active ||
       (dev->tx_builder.frame_count == 0u))
    {
        return HAL_ERROR;
    }

    taskENTER_CRITICAL();
    if(dev->tx_builder.controller_epoch != dev->tx_scheduler.controller_epoch)
    {
        taskEXIT_CRITICAL();
        canbus_tx_build_cancel(dev);
        return HAL_ERROR;
    }
    switch(dev->tx_builder.kind)
    {
    case CANBUS_TX_BUILD_CRITICAL:
        ok = ams_can_tx_publish_critical(&dev->tx_scheduler,
                                         dev->tx_builder.generation,
                                         dev->tx_builder.publish_tick,
                                         ams_can_tx_staging(&dev->tx_scheduler),
                                         dev->tx_builder.frame_count);
        break;
    case CANBUS_TX_BUILD_PROTECTED:
        ok = ams_can_tx_publish_protected(&dev->tx_scheduler,
                                          dev->tx_builder.generation,
                                          dev->tx_builder.publish_tick,
                                          ams_can_tx_staging(&dev->tx_scheduler),
                                          dev->tx_builder.frame_count,
                                          required_count,
                                          &stale_generation);
        break;
    case CANBUS_TX_BUILD_DETAIL:
        ok = ams_can_tx_publish_detail(&dev->tx_scheduler,
                                       dev->tx_builder.generation,
                                       dev->tx_builder.publish_tick,
                                       ams_can_tx_staging(&dev->tx_scheduler),
                                       dev->tx_builder.frame_count);
        break;
    case CANBUS_TX_BUILD_TUNING:
        ok = ams_can_tx_publish_tuning(&dev->tx_scheduler,
                                       dev->tx_builder.generation,
                                       dev->tx_builder.publish_tick,
                                       ams_can_tx_staging(&dev->tx_scheduler),
                                       dev->tx_builder.frame_count);
        break;
    default:
        break;
    }
    taskEXIT_CRITICAL();

    memset(&dev->tx_builder, 0, sizeof(dev->tx_builder));
    if(!ok)
    {
        canbus_increment_u32_sat(&dev->tx_build_commit_reject_count);
        return HAL_ERROR;
    }

    canbus_tx_abort_stale(dev);
    canbus_tx_kick(dev);
    return HAL_OK;
}

static void canbus_tx_abort_stale(canbus_device_t *dev)
{
    uint32_t abort_mask = 0u;

    if((dev == NULL) || !dev->initialized)
    {
        return;
    }

    /* Keep mailbox results pending until the abort request is written. */
    taskENTER_CRITICAL();
    canbus_tx_hold_results(dev, true);
    for(uint8_t i = 0u; i < CAN_MAILBOXES; i++)
    {
        canbus_tx_mailbox_meta_t *meta = &dev->tx_mailbox_meta[i];
        if((meta->state == CANBUS_TX_MB_LOADED) &&
           ams_can_tx_token_requires_abort(&dev->tx_scheduler, &meta->token) &&
           (meta->controller_epoch == dev->tx_scheduler.controller_epoch))
        {
            meta->state = CANBUS_TX_MB_ABORT_REQUESTED;
            ams_can_tx_mark_abort_requested(&dev->tx_scheduler, &meta->token);
            abort_mask |= (1u << i);
            canbus_increment_u32_sat(&dev->tx_abort_request_count);
        }
    }

    /* Keep the mask tied to the same mailbox owners until the hardware write. */
    if(abort_mask != 0u)
    {
        HAL_StatusTypeDef status = canbus_abort_mailboxes(dev, abort_mask);
        if(status != HAL_OK)
        {
            for(uint8_t i = 0u; i < CAN_MAILBOXES; i++)
            {
                canbus_tx_mailbox_meta_t *meta = &dev->tx_mailbox_meta[i];
                if((meta->state == CANBUS_TX_MB_ABORT_REQUESTED) &&
                   ((abort_mask & (1u << i)) != 0u) &&
                   (meta->controller_epoch == dev->tx_scheduler.controller_epoch))
                {
                    meta->state = CANBUS_TX_MB_LOADED;
                    ams_can_tx_mark_abort_failed(&dev->tx_scheduler,
                                                 &meta->token);
                    canbus_increment_u32_sat(&dev->tx_abort_request_fail_count);
                }
            }
        }
    }
    canbus_tx_hold_results(dev, false);
    taskEXIT_CRITICAL();
}

void canbus_tx_reset_mailbox_metadata(canbus_device_t *dev)
{
    for(uint8_t i = 0u; i < CAN_MAILBOXES; i++)
    {
        memset(&dev->tx_mailbox_meta[i], 0, sizeof(dev->tx_mailbox_meta[i]));
        dev->tx_mailbox_meta[i].state = CANBUS_TX_MB_FREE;
    }
}

void canbus_tx_note_busoff(canbus_device_t *dev)
{
    if((dev == NULL) || !dev->initialized)
    {
        return;
    }
    taskENTER_CRITICAL();
    canbus_begin_settlement(dev);
    taskEXIT_CRITICAL();
    /* Keep tokens until hardware completes/aborts. ABOM must never retry an
     * old enable command after software has forgotten its mailbox owner. */
    (void)canbus_abort_mailboxes(dev, CANBUS_ALL_MAILBOXES);
}

bool canbus_tx_mailboxes_settled(const canbus_device_t *dev)
{
    if(dev->tx_pump_busy || dev->tx_results_held || can_busy() != 0u)
    {
        return false;
    }
    for(uint8_t i = 0u; i < CAN_MAILBOXES; i++)
    {
        if(dev->tx_mailbox_meta[i].state != CANBUS_TX_MB_FREE)
        {
            return false;
        }
    }
    return true;
}

bool canbus_tx_note_recovered_for_sequence(canbus_device_t *dev,
                                                     uint32_t expected_sequence)
{
    bool mailboxes_settled;
    bool transport_ready;

    if((dev == NULL) || !dev->initialized)
    {
        return false;
    }

    /* Recovery settlement and controller-epoch reset are one transaction with
     * respect to physical BOFF identity. Check the sequence and controller
     * state, since ABOM may already have cleared the electrical BOFF condition. */
    taskENTER_CRITICAL();
    transport_ready =
        dev->started && dev->notification_active && (can_state() == CAN_ON_BUS) &&
        (dev->busoff_event_sequence == expected_sequence);
    mailboxes_settled = transport_ready && canbus_tx_mailboxes_settled(dev);
    if(!mailboxes_settled ||
       (dev->busoff_event_sequence != expected_sequence) ||
       canbus_hardware_busoff(dev))
    {
        taskEXIT_CRITICAL();
        if(!mailboxes_settled)
        {
            (void)canbus_abort_mailboxes(dev, CANBUS_ALL_MAILBOXES);
        }
        return false;
    }

    ams_can_tx_controller_epoch_reset(&dev->tx_scheduler);
    canbus_tx_reset_mailbox_metadata(dev);
    /* Recovery is a freshness boundary. The task republishes current charger
     * decisions and a complete protected bundle before TX resumes. */
    memset(&dev->tx_scheduler.critical_active, 0,
           sizeof(dev->tx_scheduler.critical_active));
    memset(&dev->tx_scheduler.protected_active, 0,
           sizeof(dev->tx_scheduler.protected_active));
    dev->tx_phase = CANBUS_TX_REFRESH;
    dev->settlement_timed = false;
    canbus_increment_u32_sat(&dev->tx_recovery_epoch_count);
    taskEXIT_CRITICAL();
    return true;
}

void canbus_tx_resume_after_refresh(canbus_device_t *dev)
{
    if((dev == NULL) || !dev->initialized) return;
    taskENTER_CRITICAL();
    if(dev->tx_phase == CANBUS_TX_REFRESH &&
       dev->busoff_event_sequence == dev->busoff_event_consumed_sequence &&
       !dev->tx_latched_inhibit && !canbus_hardware_busoff(dev))
    {
        dev->tx_phase = CANBUS_TX_RUNNING;
    }
    taskEXIT_CRITICAL();
    canbus_tx_kick(dev);
}

static void canbus_tx_note_charger_complete_from_isr(const canbus_tx_mailbox_meta_t *meta)
{
    charger_t *ccs = &app.board.charger;
    if(meta->source_tag == CANBUS_TX_TAG_CHARGER_NORMAL)
    {
        ccs->tx_fail = false;
        ccs->last_tx_status = HAL_OK;
        canbus_increment_u32_sat(&ccs->tx_count);
    }
    else if(meta->source_tag == CANBUS_TX_TAG_CHARGER_SHUTDOWN)
    {
        ccs->tx_fail = false;
        ccs->last_tx_status = HAL_OK;
        ccs->last_shutdown_status = HAL_OK;
        canbus_increment_u32_sat(&ccs->tx_count);
        canbus_increment_u32_sat(&ccs->shutdown_tx_count);
        if(ccs->shutdown_pending &&
           (ccs->shutdown_request_count == meta->request_id))
        {
            if(ccs->shutdown_frames_remaining > 0u)
            {
                ccs->shutdown_frames_remaining--;
            }
            if(ccs->shutdown_frames_remaining == 0u)
            {
                ccs->shutdown_pending = false;
            }
        }
    }
}

static void canbus_tx_complete_callback(canbus_device_t *dev,
                                        uint8_t mailbox_index,
                                        bool aborted)
{
    canbus_tx_mailbox_meta_t meta;
    UBaseType_t mask;

    if((dev == NULL) || (mailbox_index >= CAN_MAILBOXES))
    {
        return;
    }

    mask = CANBUS_ISR_ENTER_CRITICAL();
    meta = dev->tx_mailbox_meta[mailbox_index];
    if((meta.state != CANBUS_TX_MB_LOADED) &&
       (meta.state != CANBUS_TX_MB_ABORT_REQUESTED))
    {
        canbus_increment_u32_sat(&dev->tx_unexpected_callback_count);
        CANBUS_ISR_EXIT_CRITICAL(mask);
        return;
    }

    if(meta.controller_epoch != dev->tx_scheduler.controller_epoch)
    {
        canbus_increment_u32_sat(&dev->tx_unexpected_callback_count);
        memset(&dev->tx_mailbox_meta[mailbox_index], 0,
               sizeof(dev->tx_mailbox_meta[mailbox_index]));
        dev->tx_mailbox_meta[mailbox_index].state = CANBUS_TX_MB_FREE;
        CANBUS_ISR_EXIT_CRITICAL(mask);
        return;
    }

    uint32_t age = CANBUS_ISR_TICK() - meta.loaded_tick;
    if(age > dev->tx_max_residence_ms) dev->tx_max_residence_ms = age;
    if(aborted)
    {
        canbus_increment_u32_sat(&dev->tx_abort_complete_count);
    }
    else
    {
        canbus_increment_u32_sat(&dev->tx_complete_count);
        if(meta.state == CANBUS_TX_MB_ABORT_REQUESTED)
        {
            canbus_increment_u32_sat(&dev->tx_abort_race_complete_count);
        }
        canbus_tx_note_charger_complete_from_isr(&meta);
    }
    ams_can_tx_mark_complete(&dev->tx_scheduler, &meta.token, !aborted, CANBUS_ISR_TICK());
    memset(&dev->tx_mailbox_meta[mailbox_index], 0,
           sizeof(dev->tx_mailbox_meta[mailbox_index]));
    dev->tx_mailbox_meta[mailbox_index].state = CANBUS_TX_MB_FREE;
    CANBUS_ISR_EXIT_CRITICAL(mask);

    /* Refill only after the interrupt has retired its entire event snapshot. */
}

void canbus_irq_handler(void)
{
    canbus_device_t *const dev = &app.board.canbus;
    const can_events_t events = can_events();
    if(!dev->initialized) return;

    canbus_note_irq_error(dev, &events);
    const uint8_t done = events.sent | events.lost | events.failed | events.cancelled;
    for(uint8_t i = 0u; i < CAN_MAILBOXES; i++)
    {
        const uint8_t bit = (uint8_t)(1u << i);
        if((done & bit) != 0u)
        {
            canbus_tx_complete_callback(dev, i, (events.sent & bit) == 0u);
        }
    }
    if((events.waiting & 1u) != 0u)
    {
        canbus_receive_fifo0(dev);
    }
    if(!dev->tx_results_held)
    {
        canbus_tx_kick_from_isr(dev);
    }
}
