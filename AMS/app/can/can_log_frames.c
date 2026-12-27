/**
 * @file can_log_frames.c
 * @author Mahad Faisal* (current implementation, 2026)
 * @note First version by Cole Bardin (cab572@drexel.edu)
 * @brief messages for the logger: the pack, every cell and temperature, and the detail snapshot
 */

#include "app/can/can_frames_internal.h"
#include "app/tasks/error_task.h"
#include "drivers/can/ams_can_logger.h"
#include "platform/lib/num.h"

#include <math.h>
#include <string.h>


/* Bench topology sends one detail phase per configured SMB.  The normal
 * vehicle image uses five phases; this temporary one-SMB image uses one. */
#define CAN_TELEMETRY_PHASE_COUNT NSMBS

static uint16_t logger_elapsed_deciseconds(uint32_t now, uint32_t then)
{
    if(then == 0u)
    {
        return 0xFFFFu;
    }

    return sat_u16((now - then) / 100u);
}

static uint8_t logger_count_bits(uint32_t x)
{
    return (uint8_t)__builtin_popcount(x);
}

HAL_StatusTypeDef send_logger_frame(canbus_device_t *canbus, uint32_t id, const uint8_t payload[8])
{
    return canbus_send(canbus, CAN_ID_STD, id, payload);
}

static uint16_t temp_deci_c_for_logger(const app_data_t *data, uint8_t seg, uint8_t sensor)
{
    if(!can_temperature_fresh(data) ||
       (seg >= accumulator_configured_smb_count(&data->acc)) ||
       (sensor >= NTEMPS) ||
       !accumulator_temp_sensor_usable(&data->acc, seg, sensor))
    {
        return AMS_LOGGER_TEMP_INVALID_DECI_C;
    }

    return (uint16_t)accumulator_temp_deci_c(&data->acc, seg, sensor);
}

static uint16_t temp_deci_c_for_logger_view(const app_data_t *data,
                                            const can_measurement_view_t *view,
                                            uint8_t seg,
                                            uint8_t sensor)
{
    if((view != NULL) && (view->snapshot != NULL))
    {
        if((seg >= NSMBS) || (sensor >= NTEMPS) ||
           ((view->temp_usable_mask[seg] &
             (1UL << sensor)) == 0u))
        {
            return AMS_LOGGER_TEMP_INVALID_DECI_C;
        }
        return (uint16_t)view->snapshot->temp_deci_c[seg][sensor];
    }
    return temp_deci_c_for_logger(data, seg, sensor);
}

static uint16_t cell_mv_for_logger(const app_data_t *data, uint8_t seg, uint8_t cell)
{
    if((data == NULL) ||
       (seg >= accumulator_configured_smb_count(&data->acc)) ||
       (cell >= NCELLS))
    {
        return 0u;
    }

    return accumulator_cell_voltage_mv(&data->acc, seg, cell);
}

static uint16_t cell_mv_for_logger_view(const app_data_t *data,
                                        const can_measurement_view_t *view,
                                        uint8_t seg,
                                        uint8_t cell)
{
    if((view != NULL) && (view->snapshot != NULL))
    {
        if((seg >= NSMBS) || (cell >= NCELLS) ||
           ((view->cell_usable_mask[seg] &
             (uint16_t)(1u << cell)) == 0u))
        {
            return 0u;
        }
        return view->snapshot->cell_mv[seg][cell];
    }
    return cell_mv_for_logger(data, seg, cell);
}

static uint8_t logger_max_fan_decipct(const app_data_t *data)
{
    float max_duty = 0.0f;

    if(data == NULL)
    {
        return 0u;
    }

    for(uint8_t fan = 0u; fan < NFANS; fan++)
    {
        if(isfinite(data->board.fans[fan].percent) &&
           (data->board.fans[fan].percent > max_duty))
        {
            max_duty = data->board.fans[fan].percent;
        }
    }

    if(max_duty >= 100.0f)
    {
        return 100u;
    }

    return (uint8_t)(max_duty + 0.5f);
}

static bool logger_charger_hw_fault(const charger_t *ccs)
{
    if(ccs == NULL)
    {
        return true;
    }

    return charger_status_inhibit(ccs);
}

static HAL_StatusTypeDef send_logger_summaries(canbus_device_t *canbus,
                                               const app_data_t *data,
                                               const can_measurement_view_t *view,
                                               uint8_t sequence)
{
    if((canbus == NULL) || (data == NULL))
    {
        return HAL_ERROR;
    }

    HAL_StatusTypeDef ret = HAL_OK;
    const accumulator_t *acc = &data->acc;
    const charger_t *ccs = &data->board.charger;
    const bool charger_hw_fault = logger_charger_hw_fault(ccs);
    const bool disable_charge = logger_disable_charge(data, charger_hw_fault);
    const adbms6830_spi_debug_t *smb_dbg = &acc->smb.spi_debug;
    const adbms2950_spi_debug_t *apm_dbg = adbms2950_spi_debug_get(&acc->apm);

    SEND_LOG(ret, canbus, CAN_ID_LOG_HEARTBEAT, log_heartbeat,
        .version = AMS_LOGGER_PROTOCOL_VERSION,
        .sequence = sequence,
        .state = (uint8_t)data->state,
        .bms_ok = data->bms_state,
        /* Legacy AIR_STATE means AIR_CONTROL_MCU control-net sense. */
        .air_state = data->air_state,
        .imd_ok = data->imd_ok,
        .hard_fault = data->hard_fault,
        .soft_fault = data->soft_fault,
        .charger_fault = data->charger_fault,
        .can_fault = data->canbus_fault,
        .bms_inhibited = data->bms_output_inhibit,
        .voltage_valid = (view != NULL) ? view->voltage_valid : data->voltage_valid,
        .current_valid = (view != NULL) ? view->current_valid : data->current_valid,
        .temp_valid = (view != NULL) ? view->temperature_valid : data->temp_valid,
        .voltage_read_fault = data->voltage_read_fault,
        .temp_read_fault = data->temp_read_fault,
        .sensor_fault = data->current_sensor_fault,
        .voltage_latched = data->voltage_fault_latched,
        .temp_latched = data->temp_fault_latched,
        .current_fault = data->current_fault,
        .current_sensor_fault = data->current_sensor_fault,
        .current_warning = data->current_overcurrent_warning,
        .current_pending = data->current_overcurrent_pending,
        .current_confirmed = data->current_overcurrent_fault,
        .current_latched = data->current_fault_latched,
        .fuse_fault = data->fuse_fault,
        .estimator_fault = data->estimator_fault,
        .uptime = sat_u16(osKernelGetTickCount() / 1000u));

    SEND_LOG(ret, canbus, CAN_ID_LOG_FAULT_REASONS, log_fault_reasons,
        .voltage = (uint8_t)data->voltage_fault_reason,
        .voltage_latched = (uint8_t)data->voltage_fault_latched_reason,
        .temp = (uint8_t)data->temp_fault_reason,
        .temp_pending = (uint8_t)data->temp_fault_pending_reason,
        .temp_latched = (uint8_t)data->temp_fault_latched_reason,
        .current = (uint8_t)data->current_fault_reason,
        .current_latched = (uint8_t)data->current_fault_latched_reason,
        .current_mode = (uint8_t)data->current_fault_mode);

    SEND_LOG(ret, canbus, CAN_ID_LOG_PACK, log_pack,
        .pack_voltage = sat_u16_scaled((view != NULL) ? view->pack_voltage_V :
                                       ((data->total_voltage > 0.0f) ?
                                        data->total_voltage : acc->total_volt),
                                       10.0f),
        .pack_current = sat_i16_scaled((view != NULL) ? view->current_A : data->current, 10.0f),
        .min_cell = (view != NULL) ? view->min_cell_mv : acc->min_voltage_mv,
        .max_cell = (view != NULL) ? view->max_cell_mv : acc->max_voltage_mv);

    SEND_LOG(ret, canbus, CAN_ID_LOG_TEMP, log_temp,
        .max_temp = (view != NULL) ? view->max_temp_deci_c : acc->max_temp_deci_c,
        .min_temp = (view != NULL) ? view->min_temp_deci_c : acc->min_temp_deci_c,
        .avg_temp = (view != NULL) ? view->avg_temp_deci_c :
                    sat_i16_scaled((data->avg_temp != 0.0f) ? data->avg_temp : acc->avg_temp,
                                   10.0f),
        .max_fan = logger_max_fan_decipct(data),
        .temp_warning = data->temp_warning,
        .fan_max = data->temp_fan_max,
        .charge_stop = data->temp_charge_stop,
        .overtemp_pending = data->temp_overtemp_pending,
        .overtemp = data->overtemp_fault,
        .severe_overtemp = data->severe_overtemp_fault);

    SEND_LOG(ret, canbus, CAN_ID_LOG_VOLTAGE_HEALTH, log_voltage_health,
        .max_cell_segment = (view != NULL) ? view->max_cell_seg : data->max_voltage_seg,
        .max_cell_index = (view != NULL) ? view->max_cell_index : data->max_voltage_cell,
        .min_cell_segment = (view != NULL) ? view->min_cell_seg : data->min_voltage_seg,
        .min_cell_index = (view != NULL) ? view->min_cell_index : data->min_voltage_cell,
        .usable_cells = sat_u8_u32((view != NULL) ? view->usable_cell_count :
                                                    data->voltage_usable_cell_count),
        .updated_cells = sat_u8_u32(data->voltage_updated_cell_count),
        .stale_cells = sat_u8_u32(data->voltage_stale_cell_count),
        .bad_checksum = sat_u8_u32(data->voltage_pec_fail_cell_count));

    SEND_LOG(ret, canbus, CAN_ID_LOG_TEMP_HEALTH, log_temp_health,
        .max_temp_segment = (view != NULL) ? view->max_temp_seg : data->max_temp_seg,
        .max_temp_index = (view != NULL) ? view->max_temp_index : data->max_temp_sensor,
        .min_temp_segment = (view != NULL) ? view->min_temp_seg : data->min_temp_seg,
        .min_temp_index = (view != NULL) ? view->min_temp_index : data->min_temp_sensor,
        .usable_temps = sat_u8_u32((view != NULL) ? view->usable_temp_count :
                                                    data->temp_usable_sensor_count),
        .updated_temps = sat_u8_u32(data->temp_updated_sensor_count),
        .stale_temps = sat_u8_u32(data->temp_stale_sensor_count),
        .invalid_temps = sat_u8_u32(data->temp_invalid_sensor_count));

    SEND_LOG(ret, canbus, CAN_ID_LOG_CHARGER, log_charger,
        .target_voltage = sat_u16_scaled(ccs->target_voltage, 10.0f),
        .target_current = sat_u16_scaled(ccs->target_current, 10.0f),
        .voltage = sat_u16_scaled(ccs->read_voltage, 10.0f),
        .hardware_fail = ccs->hardware_fail,
        .overtemp_fail = ccs->overtemp_fail,
        .input_voltage_fail = ccs->input_volt_fail,
        .voltage_sense_fail = ccs->voltage_sense_fail,
        .communication_fail = ccs->communication_fail || ccs->remote_communication_fail || ccs->tx_fail,
        .temp_stop = data->temp_charge_stop,
        .voltage_stop = data->charge_voltage_stop,
        .charge_disabled = disable_charge,
        .charger_flags = ccs->flags);

    SEND_LOG(ret, canbus, CAN_ID_LOG_CURRENT, log_current,
        .pack_current = sat_i16_scaled((view != NULL) ? view->current_A : data->current, 10.0f),
        .range = (uint8_t)data->current_selected_range,
        .reading = (uint8_t)data->current_meas_reason,
        .fault = (uint8_t)data->current_fault_reason,
        .fault_latched = (uint8_t)data->current_fault_latched_reason,
        .pending = sat_u16(data->current_fault_state.pending_ms));

    SEND_LOG(ret, canbus, CAN_ID_LOG_CELL_CHIPS, log_cell_chips,
        .status = (uint8_t)smb_dbg->last_status,
        .transfer = (uint8_t)smb_dbg->last_xfer_status,
        .last_op = (uint8_t)smb_dbg->last_op,
        .errors = sat_u8_u32(smb_dbg->error_count),
        .bad_checksum = smb_dbg->last_read_pec_fail_mask,
        .wrong_counter = smb_dbg->cmd_counter_mismatch_mask);

    SEND_LOG(ret, canbus, CAN_ID_LOG_CELL_CHIP_COUNTS, log_cell_chip_counts,
        .errors = sat_u16(smb_dbg->error_count),
        .counter_errors = sat_u16(smb_dbg->cmd_counter_error_count),
        .good_checksum = smb_dbg->last_read_pec_pass_mask,
        .last_command = (uint16_t)((smb_dbg->last_cmd[0] << 8u) | smb_dbg->last_cmd[1]));

    can_log_pack_monitor_t monitor = {0};
    if(apm_dbg != NULL)
    {
        monitor = (can_log_pack_monitor_t){
            .status = (uint8_t)apm_dbg->last_status,
            .transfer = (uint8_t)apm_dbg->last_xfer_status,
            .last_op = (uint8_t)apm_dbg->last_op,
            .errors = sat_u8_u32(apm_dbg->error_count),
            .bad_checksum = apm_dbg->last_read_pec_fail_mask,
            .enabled = apm_dbg->enabled,
            .chips = (uint8_t)acc->apm.num_ics };
    }
    uint8_t payload[8];
    can_log_pack_monitor_pack(&monitor, payload);
    ret |= send_logger_frame(canbus, CAN_ID_LOG_PACK_MONITOR, payload);

    SEND_LOG(ret, canbus, CAN_ID_LOG_TASKS, log_tasks,
        .stopped = data->heartbeat.stale_mask,
        .seen = data->heartbeat.seen_mask,
        .stopped_safety = data->heartbeat.safety_stale_mask,
        .task_fault = data->task_heartbeat_fault,
        .log_task_fault = data->logger_heartbeat_fault,
        .log_task_heartbeat = sat_u8_u32(data->heartbeat.count[AMS_HEARTBEAT_LOGGER]));

    SEND_LOG(ret, canbus, CAN_ID_LOG_CAN, log_can,
        .error_code = data->can_error_code,
        .bus_offs = sat_u8_u32(data->can_busoff_count),
        .errors = sat_u8_u32(data->can_error_count),
        .recoveries = sat_u8_u32(data->can_recover_count),
        .bus_off_fault = data->can_busoff_fault,
        .recovering = data->can_recover_pending);

    /* V4 transport diagnostics let the ECU/post-run logger distinguish
     * intentional source supersession from physical-bus/ECU-side loss.
     * This is observational detail only and never participates in authority. */
    SEND_LOG(ret, canbus, CAN_ID_LOG_CAN_SEND, log_can_send,
        .late_protected = sat_u16(canbus->tx_scheduler.protected_deadline_miss),
        .replaced_detail = sat_u16(canbus->tx_scheduler.detail_superseded),
        .dropped_detail = sat_u16(canbus->tx_scheduler.detail_discarded_on_recovery),
        .replaced_protected = sat_u8_u32(canbus->tx_scheduler.protected_superseded),
        .suspended = canbus->tx_phase != CANBUS_TX_RUNNING,
        .latched_inhibit = canbus->tx_latched_inhibit,
        .bus_off = data->can_busoff_fault,
        .recovering = data->can_recover_pending,
        .detail_overflow = canbus->tx_build_detail_overflow_count != 0u,
        .commit_rejected = canbus->tx_build_commit_reject_count != 0u);

    SEND_LOG(ret, canbus, CAN_ID_LOG_SAFETY, log_safety,
        .reset_flags = data->reset_flags,
        .last_panic = sat_u8_u32(data->last_panic_reason),
        .panics = sat_u8_u32(data->safety_panic_count),
        .blocked_bms_ok = sat_u8_u32(data->bms_output_block_count),
        .panic_active = ams_safety_panic_active(),
        .bms_inhibited = data->bms_output_inhibit,
        .balance_inhibited = data->balance_inhibit,
        .bms_ok = data->bms_state,
        .hard_fault = data->hard_fault,
        .task_fault = data->task_heartbeat_fault,
        .log_task_fault = data->logger_heartbeat_fault);

    SEND_LOG(ret, canbus, CAN_ID_LOG_WATCHDOG, log_watchdog,
        .enabled = data->watchdog_runtime_enabled,
        .started = data->watchdog_hw_started,
        .feeding = ams_safety_watchdog_ok(data),
        .last_block = sat_u8_u32(data->watchdog_last_block_reason),
        .feeds = sat_u16(data->watchdog_feed_count),
        .blocks = sat_u16(data->watchdog_block_count),
        .since_last_feed = logger_elapsed_deciseconds(osKernelGetTickCount(),
                                                      data->watchdog_last_feed_tick));

    SEND_LOG(ret, canbus, CAN_ID_LOG_CELL_CHIP_CHECKS, log_cell_chip_checks,
        .scans = sat_u16(data->adbms_scan_count),
        .status_checks = sat_u8_u32(data->adbms_status_diag_count),
        .config_checks = sat_u8_u32(data->adbms_config_diag_count),
        .open_wire_checks = sat_u8_u32(data->adbms_open_wire_diag_count),
        .last_status = (uint8_t)data->adbms_last_diag_status,
        .fault = data->adbms_diag_fault,
        .config_fault = data->adbms_config_fault,
        .status_fault = data->adbms_status_fault,
        .open_wire_fault = data->adbms_open_wire_fault,
        .scan_active = data->adbms_scan_active,
        .hil_build = (AMS_HIL_REPLACE_ADBMS != 0),
        .balance_write_fault = data->adbms_balance_write_fault,
        .voltage_degraded = data->adbms_voltage_redundancy_degraded,
        .hil_measured = data->hil.meas.fresh != 0u,
        .hil_truth = data->hil.truth.fresh != 0u,
        .hil_summary = data->hil.summary.fresh != 0u,
        .temp_unavailable = !data->temp_valid,
        .chips_ready = data->acc.smb_ready,
        .last_scan_ok = data->adbms_last_voltage_scan_ok,
        .only_c_readings = data->adbms_voltage_redundancy_degraded,
        .s_reading_fault = (data->adbms_fault_active_mask & AMS_ADBMS_FAULT_S_REDUNDANCY) != 0u);

    current_sensor_t current_snapshot;
    ams_current_window_lock();
    current_snapshot = data->board.current_sensor;
    ams_current_window_unlock();
    const current_sensor_t *cur = &current_snapshot;
    SEND_LOG(ret, canbus, CAN_ID_LOG_CURRENT_ADC, log_current_adc,
        .count_800a = cur->count_high,
        .count_50a = cur->count_low,
        .range = (uint8_t)data->current_selected_range,
        .reading = (uint8_t)data->current_meas_reason,
        .fresh_800a = cur->count_high_fresh,
        .fresh_50a = cur->count_low_fresh,
        .last_read_ok = cur->last_read_ok,
        .current_valid = cur->current_valid,
        .sensor_fault = data->current_sensor_fault,
        .zero_calibrated = cur->zero_calibrated,
        .zero_count = sat_u8_u32(cur->zero_cal_count));

    SEND_LOG(ret, canbus, CAN_ID_LOG_CHARGER_DETAIL, log_charger_detail,
        .current = sat_i16_scaled(ccs->read_current, 10.0f),
        .disable_reasons = ccs->disable_reason_mask,
        .last_send = (uint8_t)ccs->last_tx_status,
        .sent = sat_u8_u32(ccs->tx_count),
        .received = sat_u8_u32(ccs->rx_count),
        .send_errors = sat_u8_u32(ccs->tx_fail_count));

    SEND_LOG(ret, canbus, CAN_ID_LOG_RTOS_MEMORY, log_rtos_memory,
        .heap_free = sat_u16(data->rtos_heap_free_bytes / 16u),
        .heap_least = sat_u16(data->rtos_heap_min_ever_free_bytes / 16u),
        .stack_low = data->rtos_stack_warn_mask,
        .stack_least = sat_u8_u32(data->rtos_min_stack_high_water_words),
        .fault = data->rtos_fault,
        .stack_warning = data->rtos_stack_warning,
        .heap_warning = data->rtos_heap_warning,
        .stack_overflow = (data->rtos_fault_flags & AMS_RTOS_FAULT_FLAG_STACK_OVERFLOW) != 0u,
        .out_of_heap = (data->rtos_fault_flags & AMS_RTOS_FAULT_FLAG_MALLOC_FAILED) != 0u,
        .assert_failed = (data->rtos_fault_flags & AMS_RTOS_FAULT_FLAG_ASSERT_FAILED) != 0u,
        .stack_critical = data->rtos_stack_critical);

    if(AMS_ENABLE_APM_2950)
    {
        const adbms2950_health_t *apm = &acc->apm.health;
        const adbms2950_redundant_sample_t *red = &acc->apm.redundant_sample;
        const uint32_t age_ms = (apm->last_update_ms != 0u) ?
            (uint32_t)(osKernelGetTickCount() - apm->last_update_ms) : UINT32_MAX;

        SEND_LOG(ret, canbus, CAN_ID_LOG_PACK_MONITOR_SAMPLE, log_pack_monitor_sample,
            .current_1 = apm->current_valid ? sat_i16_scaled(apm->current_a, 100.0f) : INT16_MIN,
            .current_2 = red->valid ? sat_i16_scaled(red->current2_a, 100.0f) : INT16_MIN,
            .voltage_1 = apm->pack_voltage_valid ? sat_u16_scaled(apm->pack_voltage_v, 10.0f) : UINT16_MAX,
            .voltage_2 = red->valid ? sat_u16_scaled(red->pack_voltage2_v, 10.0f) : UINT16_MAX);

        SEND_LOG(ret, canbus, CAN_ID_LOG_PACK_MONITOR_HEALTH, log_pack_monitor_health,
            .initialized = apm->initialized,
            .id_valid = apm->sid_valid,
            .config_valid = apm->config_valid,
            .sample_valid = apm->sample_valid,
            .current_valid = apm->current_valid,
            .voltage_valid = apm->pack_voltage_valid,
            .reference_up = apm->refup,
            .snapshot = apm->snapshot_active,
            .stage = (uint8_t)apm->last_stage,
            .reason = (uint8_t)apm->last_reason,
            .device = apm->device_id,
            .conversions = apm->i1_conversion_count,
            .age = sat_u16_scaled((float)age_ms, 1.0f));

        SEND_LOG(ret, canbus, CAN_ID_LOG_PACK_MONITOR_RAW, log_pack_monitor_raw,
            .current_1 = apm->i1_raw,
            .voltage_1 = apm->vb1_raw,
            .phase = apm->i1_conversion_phase,
            .calibration = (uint8_t)acc->apm.calibration.profile);
    }

    return ret;
}

/* The messages of one segment. sequence: of the snapshot, the frame has its low 5 bits. */
static HAL_StatusTypeDef send_logger_cells(canbus_device_t *canbus, const app_data_t *data,
                                           const can_measurement_view_t *view, uint8_t seg, uint8_t sequence)
{
    HAL_StatusTypeDef ret = HAL_OK;
    for(uint8_t cell = 0u; cell < NCELLS; cell = (uint8_t)(cell + 3u))
    {
        SEND_LOG(ret, canbus, CAN_ID_LOG_CELLS, log_cells,
            .segment = seg,
            .sequence = sequence,
            .first_cell = cell,
            .cell_0 = cell_mv_for_logger_view(data, view, seg, cell),
            .cell_1 = cell_mv_for_logger_view(data, view, seg, (uint8_t)(cell + 1u)),
            .cell_2 = cell_mv_for_logger_view(data, view, seg, (uint8_t)(cell + 2u)));
    }
    return ret;
}

static HAL_StatusTypeDef send_logger_temps(canbus_device_t *canbus, const app_data_t *data,
                                           const can_measurement_view_t *view, uint8_t seg, uint8_t sequence)
{
    HAL_StatusTypeDef ret = HAL_OK;
    for(uint8_t sensor = 0u; sensor < NTEMPS; sensor = (uint8_t)(sensor + 3u))
    {
        SEND_LOG(ret, canbus, CAN_ID_LOG_TEMPS, log_temps,
            .segment = seg,
            .sequence = sequence,
            .first_sensor = sensor,
            .temp_0 = (int16_t)temp_deci_c_for_logger_view(data, view, seg, sensor),
            .temp_1 = (int16_t)temp_deci_c_for_logger_view(data, view, seg, (uint8_t)(sensor + 1u)),
            .temp_2 = (int16_t)temp_deci_c_for_logger_view(data, view, seg, (uint8_t)(sensor + 2u)));
    }
    return ret;
}

static HAL_StatusTypeDef send_logger_masks(canbus_device_t *canbus, const accumulator_t *acc,
                                           const can_measurement_view_t *view, uint8_t seg, uint8_t sequence)
{
    HAL_StatusTypeDef ret = HAL_OK;
    const bool fitted = seg < accumulator_configured_smb_count(acc);
    const bool from_view = (view != NULL) && (view->snapshot != NULL);
    const uint16_t pec = fitted ? acc->pec_fail_voltage_mask[seg] : 0u;

    SEND_LOG(ret, canbus, CAN_ID_LOG_CELL_MASKS, log_cell_masks,
        .segment = seg,
        .sequence = sequence,
        .updated = fitted ? acc->updated_voltage_mask[seg] : 0u,
        .usable = from_view ? view->cell_usable_mask[seg] : (fitted ? acc->usable_voltage_mask[seg] : 0u),
        .stale = fitted ? acc->stale_voltage_mask[seg] : 0u);

    SEND_LOG(ret, canbus, CAN_ID_LOG_CELL_CHECKSUMS, log_cell_checksums,
        .segment = seg,
        .sequence = sequence,
        .bad_checksum = pec,
        .bad_cells = logger_count_bits(pec));

    SEND_LOG(ret, canbus, CAN_ID_LOG_TEMP_MASKS, log_temp_masks,
        .segment = seg,
        .sequence = sequence,
        .updated = fitted ? acc->updated_temp_mask[seg] : 0u,
        .usable = from_view ? view->temp_usable_mask[seg] : (fitted ? acc->usable_temp_mask[seg] : 0u));

    SEND_LOG(ret, canbus, CAN_ID_LOG_TEMP_BAD_MASKS, log_temp_bad_masks,
        .segment = seg,
        .sequence = sequence,
        .stale = fitted ? acc->stale_temp_mask[seg] : 0u,
        .invalid = fitted ? acc->invalid_temp_mask[seg] : 0u);
    return ret;
}

static HAL_StatusTypeDef send_logger_temp_checks(canbus_device_t *canbus, const app_data_t *data)
{
    HAL_StatusTypeDef ret = HAL_OK;
    SEND_LOG(ret, canbus, CAN_ID_LOG_TEMP_CHECKS, log_temp_checks,
        .filtered_max = sat_i16_scaled(data->temp_filtered_max, 10.0f),
        .max_rate = sat_i16_scaled(data->temp_max_rate_c_per_s, 10.0f),
        .open = data->temp_open_sensor_count > 0u,
        .short_ = data->temp_short_sensor_count > 0u,
        .jump = data->temp_jump_sensor_count > 0u,
        .fast_rise = data->temp_rate_rise_sensor_count > 0u,
        .filter_valid = data->temp_usable_sensor_count > 0u,
        .fan_reason = data->fan_control_reason,
        .fan_command = sat_u8_u32((uint32_t)((isfinite(data->fan_command_percent) &&
                                              (data->fan_command_percent > 0.0f)) ?
                                             (data->fan_command_percent + 0.5f) : 0.0f)),
        .fan_on = data->fan_state,
        .fan_driver_fault = data->fan_fault,
        .temp_invalid = !data->temp_valid || data->temp_read_fault,
        .temp_fault = data->temp_fault,
        .fan_max = data->temp_fan_max);
    return ret;
}

static HAL_StatusTypeDef send_logger_checks(canbus_device_t *canbus, const accumulator_t *acc,
                                            uint8_t seg, uint8_t sequence)
{
    HAL_StatusTypeDef ret = HAL_OK;
    const bool fitted = seg < accumulator_configured_smb_count(acc);
    const uint32_t temp_open = fitted ? acc->temp_open_mask[seg] : 0u;
    const uint32_t temp_short = fitted ? acc->temp_short_mask[seg] : 0u;
    const uint32_t temp_jump = fitted ? acc->temp_jump_mask[seg] : 0u;
    const uint32_t temp_rate = fitted ? acc->temp_rate_rise_mask[seg] : 0u;
    const uint16_t voltage_jump = fitted ? acc->voltage_jump_mask[seg] : 0u;
    const uint16_t voltage_stuck = fitted ? acc->voltage_stuck_mask[seg] : 0u;

    SEND_LOG(ret, canbus, CAN_ID_LOG_TEMP_OPEN_SHORT, log_temp_open_short,
        .segment = seg,
        .sequence = sequence,
        .open = temp_open,
        .short_ = temp_short,
        .open_count = logger_count_bits(temp_open),
        .short_count = logger_count_bits(temp_short));

    SEND_LOG(ret, canbus, CAN_ID_LOG_TEMP_JUMP_RISE, log_temp_jump_rise,
        .segment = seg,
        .sequence = sequence,
        .jump = temp_jump,
        .fast_rise = temp_rate,
        .jump_count = logger_count_bits(temp_jump),
        .fast_rise_count = logger_count_bits(temp_rate));

    SEND_LOG(ret, canbus, CAN_ID_LOG_CELL_JUMP_STUCK, log_cell_jump_stuck,
        .segment = seg,
        .sequence = sequence,
        .jump = voltage_jump,
        .stuck = voltage_stuck,
        .jump_count = logger_count_bits(voltage_jump),
        .stuck_count = logger_count_bits(voltage_stuck),
        .any_jump = voltage_jump != 0u,
        .any_stuck = voltage_stuck != 0u);
    return ret;
}

static HAL_StatusTypeDef send_logger_details(canbus_device_t *canbus, const app_data_t *data)
{
    if((canbus == NULL) || (data == NULL))
    {
        return HAL_ERROR;
    }

    HAL_StatusTypeDef ret = HAL_OK;
    for(uint8_t seg = 0u; seg < NSMBS; seg++) ret |= send_logger_cells(canbus, data, NULL, seg, 0u);
    for(uint8_t seg = 0u; seg < NSMBS; seg++) ret |= send_logger_temps(canbus, data, NULL, seg, 0u);
    for(uint8_t seg = 0u; seg < NSMBS; seg++) ret |= send_logger_masks(canbus, &data->acc, NULL, seg, 0u);
    ret |= send_logger_temp_checks(canbus, data);
    for(uint8_t seg = 0u; seg < NSMBS; seg++) ret |= send_logger_checks(canbus, &data->acc, seg, 0u);
    return ret;
}

static HAL_StatusTypeDef send_logger_detail_phase(
    canbus_device_t *canbus,
    const app_data_t *data,
    const can_measurement_view_t *view,
    uint8_t phase,
    uint8_t sequence)
{
    if((canbus == NULL) || (data == NULL) || (phase >= NSMBS))
    {
        return HAL_ERROR;
    }

    HAL_StatusTypeDef ret = send_logger_cells(canbus, data, view, phase, sequence);
    ret |= send_logger_temps(canbus, data, view, phase, sequence);
    ret |= send_logger_masks(canbus, &data->acc, view, phase, sequence);
    if(phase == 0u)
    {
        ret |= send_logger_temp_checks(canbus, data);
    }
    ret |= send_logger_checks(canbus, &data->acc, phase, sequence);
    return ret;
}

static HAL_StatusTypeDef send_logger_phase(canbus_device_t *canbus,
                                            const app_data_t *data,
                                            const can_measurement_view_t *view,
                                            uint8_t phase,
                                            uint8_t sequence)
{
    if((canbus == NULL) || (data == NULL) ||
       (phase >= CAN_TELEMETRY_PHASE_COUNT))
    {
        return HAL_ERROR;
    }

    HAL_StatusTypeDef ret = HAL_OK;
    SEND_LOG(ret, canbus, CAN_ID_LOG_SNAPSHOT, log_snapshot,
        .version = AMS_LOGGER_SNAPSHOT_VERSION,
        .sequence = sequence,
        .part = phase,
        .parts = CAN_TELEMETRY_PHASE_COUNT,
        .measurement_sequence = (view != NULL) ? view->measurement_sequence : 0u);

    if(phase == 0u)
    {
        ret |= send_logger_summaries(canbus, data, view, sequence);
    }
    ret |= send_logger_detail_phase(canbus, data, view, phase, sequence);
    return ret;
}

static HAL_StatusTypeDef send_logger_telemetry(canbus_device_t *canbus, const app_data_t *data)
{
    static uint8_t sequence = 0u;
    HAL_StatusTypeDef ret;

    can_measurement_view_t view;
    can_measurement_view_build(data, NULL, &view);

    ret = send_logger_summaries(canbus, data, &view, sequence);
    ret |= send_logger_details(canbus, data);
    sequence++;

    return ret;
}

HAL_StatusTypeDef canbus_publish_detail_snapshot(
    canbus_device_t *canbus,
    const app_data_t *data,
    const can_measurement_view_t *view,
    uint8_t snapshot_sequence,
    uint32_t publish_tick
#if AMS_ENABLE_TUNING_CAN
    , const ams_tuning_snapshot_t *tuning
#endif
    )
{
#if AMS_CHARGER_ONLY_BUILD
    /* Battery observations remain available locally through the CLI. */
    return HAL_OK;
#else
    if((canbus == NULL) || (data == NULL))
    {
        return HAL_ERROR;
    }

    HAL_StatusTypeDef status = canbus_tx_build_begin(
        canbus, CANBUS_TX_BUILD_DETAIL,
        canbus_tx_next_generation(canbus), publish_tick, CANBUS_TX_TAG_NONE);
    if(status != HAL_OK)
    {
        return status;
    }

    for(uint8_t phase = 0u; phase < CAN_TELEMETRY_PHASE_COUNT; phase++)
    {
        status |= send_logger_phase(canbus, data, view, phase,
                                    snapshot_sequence);
    }
    status |= send_estimator_status(canbus, data);
    status |= send_estimator_voltage_compare(canbus, data);
#if AMS_ENABLE_TUNING_CAN
    if(tuning != NULL)
    {
        status |= send_tuning_ekf_slow(canbus, tuning);
    }
#endif
    if(AMS_ENABLE_LEGACY_CAN_TELEMETRY) status |= send_ecu_ams_phase(canbus, data, view, 0u);

    if(status == HAL_OK)
    {
        status = canbus_tx_build_commit(canbus, 0u);
    }
    else
    {
        canbus_tx_build_cancel(canbus);
    }
    return status;
#endif
}
