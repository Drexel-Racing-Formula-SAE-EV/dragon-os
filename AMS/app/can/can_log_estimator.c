/**
 * @file can_log_estimator.c
 * @author Mahad Faisal* (current implementation, 2026)
 * @note First version by Cole Bardin (cab572@drexel.edu)
 * @brief messages of the charge estimate, and the tuning messages
 */

#include "app/can/can_frames_internal.h"
#include "drivers/can/ams_can_logger.h"
#include "logic/estimator/ams_soc_ekf.h"
#include "platform/lib/num.h"

#include <math.h>
#include <string.h>

static uint16_t sat_u16_from_float(float x)
{
    if(!isfinite(x) || x <= 0.0f)
    {
        return 0u;
    }
    if(x >= 65535.0f)
    {
        return 65535u;
    }
    return (uint16_t)(x + 0.5f);
}

static int16_t sat_i16_from_float(float x)
{
    if(!isfinite(x))
    {
        return 0;
    }
    if(x >= 32767.0f)
    {
        return INT16_MAX;
    }
    if(x <= -32768.0f)
    {
        return INT16_MIN;
    }
    return (int16_t)((x >= 0.0f) ? (x + 0.5f) : (x - 0.5f));
}

HAL_StatusTypeDef send_estimator_status(canbus_device_t *canbus, const app_data_t *data)
{
    if((data == NULL) ||
       (data->estimator.enabled == 0u) ||
       (data->estimator.instance_count == 0u) ||
       (data->estimator.active_index >= data->estimator.instance_count) ||
       (data->estimator.active_index >= AMS_EKF_MAX_INSTANCES))
    {
        return HAL_OK;
    }

    const ams_ekf_instance_t *inst = &data->estimator.inst[data->estimator.active_index];
    if((inst->valid == 0u) && (data->estimator.cc_valid == 0u))
    {
        return HAL_OK;
    }

    const float soc = (inst->valid != 0u) ? inst->soc : data->estimator.cc_soc;
    const uint8_t flags = ams_estimator_status_flags(&data->estimator);
    HAL_StatusTypeDef ret = HAL_OK;
    SEND_LOG(ret, canbus, CAN_ID_LOG_ESTIMATOR, log_estimator,
        .segment = data->estimator.active_index,
        .valid = (flags & AMS_EKF_FLAG_VALID) != 0u,
        .hil_source = (flags & AMS_EKF_FLAG_HIL_SOURCE) != 0u,
        .fault = (flags & AMS_EKF_FLAG_FAULTED) != 0u,
        .stale = (flags & AMS_EKF_FLAG_STALE) != 0u,
        .clamped = (flags & AMS_EKF_FLAG_CLAMPED) != 0u,
        .only_counting = (flags & AMS_EKF_FLAG_CC_FALLBACK) != 0u,
        .model_clamped = (flags & AMS_EKF_FLAG_MODEL_CLAMPED) != 0u,
        .soh_advisory = (flags & AMS_EKF_FLAG_SOH_ADVISORY) != 0u,
        .charge = sat_u16_from_float(soc * 10000.0f),
        .innovation = sat_i16_from_float(inst->innovation_V * 1000.0f),
        .r0 = sat_u16_from_float(inst->r0_ohm * 100000.0f));
    return ret;
}

HAL_StatusTypeDef send_estimator_voltage_compare(
    canbus_device_t *canbus, const app_data_t *data)
{
    if((canbus == NULL) || (data == NULL) ||
       (data->estimator.enabled == 0u) ||
       (data->estimator.instance_count == 0u) ||
       (data->estimator.active_index >= data->estimator.instance_count) ||
       (data->estimator.active_index >= AMS_EKF_MAX_INSTANCES))
    {
        return HAL_OK;
    }

    const uint8_t active = data->estimator.active_index;
    const uint16_t bit = (uint16_t)(1u << active);
    const bool raw_valid = (data->estimator.voltage_raw_valid_mask & bit) != 0u;
    const bool avg_valid = (data->estimator.voltage_avg8_valid_mask & bit) != 0u;
    const bool iir_valid = (data->estimator.voltage_iir_valid_mask & bit) != 0u;
    const int16_t avg_minus_raw_mV =
        (raw_valid && avg_valid) ?
        sat_i16_from_float((data->estimator.voltage_avg8_V[active] -
                            data->estimator.voltage_raw_V[active]) * 1000.0f) : 0;
    const int16_t iir_minus_raw_mV =
        (raw_valid && iir_valid) ?
        sat_i16_from_float((data->estimator.voltage_iir_V[active] -
                            data->estimator.voltage_raw_V[active]) * 1000.0f) : 0;

    HAL_StatusTypeDef ret = HAL_OK;
    SEND_LOG(ret, canbus, CAN_ID_LOG_ESTIMATOR_VOLTAGE, log_estimator_voltage,
        .segment = active,
        .raw_valid = raw_valid,
        .avg8_valid = avg_valid,
        .iir_valid = iir_valid,
        .source = AMS_ESTIMATOR_VOLTAGE_SOURCE,
        .avg8_minus_raw = avg_minus_raw_mV,
        .iir_minus_raw = iir_minus_raw_mV,
        .sequence = (uint16_t)data->estimator.voltage_compare_sequence);
    return ret;
}

#if AMS_ENABLE_TUNING_CAN
bool canbus_copy_tuning_snapshot(app_data_t *data,
                                 ams_tuning_snapshot_t *out)
{
    if((data == NULL) || (out == NULL))
    {
        return false;
    }

    ams_tuning_store_t *store = &data->tuning_store;
    uint8_t index;
    taskENTER_CRITICAL();
    if(!store->published)
    {
        taskEXIT_CRITICAL();
        return false;
    }
    index = store->published_index;
    store->reader_count[index]++;
    taskEXIT_CRITICAL();

    memcpy(out, &store->buffer[index], sizeof(*out));

    taskENTER_CRITICAL();
    if(store->reader_count[index] > 0u)
    {
        store->reader_count[index]--;
    }
    taskEXIT_CRITICAL();
    return true;
}

static uint16_t tuning_u16_scaled(float value, float scale)
{
    if(!isfinite(value))
    {
        return UINT16_MAX;
    }
    return sat_u16_from_float(value * scale);
}

/* Signed tuning quantities reserve INT16_MIN as an invalid sentinel so a
 * non-finite covariance cannot silently decode as a physically meaningful
 * zero correlation. */
static int16_t tuning_i16_scaled(float value, float scale)
{
    if(!isfinite(value))
    {
        return INT16_MIN;
    }

    const float scaled = value * scale;
    if(scaled >= 32767.0f)
    {
        return INT16_MAX;
    }
    if(scaled <= -32767.0f)
    {
        return -32767;
    }
    return (int16_t)((scaled >= 0.0f) ? (scaled + 0.5f) :
                                             (scaled - 0.5f));
}

static HAL_StatusTypeDef send_tuning_ekf_fast(
    canbus_device_t *canbus,
    const ams_tuning_snapshot_t *snapshot)
{
    HAL_StatusTypeDef status = HAL_OK;
    const uint8_t sequence = (uint8_t)snapshot->snapshot_sequence;
    for(uint8_t i = 0u; i < snapshot->instance_count; i++)
    {
        const ams_tuning_segment_t *seg = &snapshot->segment[i];
        SEND_LOG(status, canbus, CAN_ID_LOG_EKF_STATE, log_ekf_state,
            .segment = i,
            .sequence = sequence,
            .charge = tuning_u16_scaled(seg->soc, 10000.0f),
            .vp1 = sat_i16_from_float(seg->vp1_v * 1000.0f),
            .vp2 = sat_i16_from_float(seg->vp2_v * 1000.0f));

        SEND_LOG(status, canbus, CAN_ID_LOG_EKF_MODEL, log_ekf_model,
            .segment = i,
            .sequence = sequence,
            .measured = tuning_u16_scaled(seg->measured_v, 1000.0f),
            .predicted = tuning_u16_scaled(seg->v_pred_v, 1000.0f),
            .innovation = sat_i16_from_float(seg->innovation_v * 1000.0f));
    }
    return status;
}

HAL_StatusTypeDef send_tuning_ekf_slow(
    canbus_device_t *canbus,
    const ams_tuning_snapshot_t *snapshot)
{
    HAL_StatusTypeDef status = HAL_OK;
    const uint8_t sequence = (uint8_t)(snapshot->snapshot_sequence & 0x3Fu);
    for(uint8_t i = 0u; i < snapshot->instance_count; i++)
    {
        const ams_tuning_segment_t *seg = &snapshot->segment[i];
        SEND_LOG(status, canbus, CAN_ID_LOG_EKF_COVARIANCE, log_ekf_covariance,
            .segment = i,
            .sequence = sequence,
            .page = 0u,
            .p_soc = tuning_u16_scaled(seg->p_soc, 1000000000.0f),
            .p_vp1 = tuning_u16_scaled(seg->p_vp1, 1000000000.0f),
            .p_vp2 = tuning_u16_scaled(seg->p_vp2, 1000000000.0f));

        SEND_LOG(status, canbus, CAN_ID_LOG_EKF_COVARIANCE, log_ekf_covariance,
            .segment = i,
            .sequence = sequence,
            .page = 1u,
            .p_r0 = tuning_u16_scaled(seg->p_r0, 1000000000000.0f),
            .measurement_noise = tuning_u16_scaled(seg->r_meas_v2, 1000000000.0f),
            .dt_clamps = (uint16_t)seg->dt_clamp_count);

        SEND_LOG(status, canbus, CAN_ID_LOG_EKF_COVARIANCE, log_ekf_covariance,
            .segment = i,
            .sequence = sequence,
            .page = 2u,
            .innovation_rejects = (uint16_t)seg->innovation_reject_count,
            .fault_flags = (uint16_t)seg->fault_flags,
            .innovation_sigma = tuning_u16_scaled(
                sqrtf(fmaxf(0.0f, seg->innovation_variance_v2)), 1000.0f));

        /* Covariance page 3: signed full-covariance cross terms. Scale 1e7
         * gives 1e-7 native-unit resolution and +/-3.2767e-3 range, which
         * comfortably covers the qualified startup and normal covariance
         * envelopes while preserving useful offline NEES precision. */
        SEND_LOG(status, canbus, CAN_ID_LOG_EKF_COVARIANCE, log_ekf_covariance,
            .segment = i,
            .sequence = sequence,
            .page = 3u,
            .p_soc_vp1 = tuning_i16_scaled(seg->p_soc_vp1, 10000000.0f),
            .p_soc_vp2 = tuning_i16_scaled(seg->p_soc_vp2, 10000000.0f),
            .p_vp1_vp2 = tuning_i16_scaled(seg->p_vp1_vp2, 10000000.0f));

        SEND_LOG(status, canbus, CAN_ID_LOG_EKF_SOH, log_ekf_soh,
            .segment = i,
            .sequence = sequence,
            .page = 0u,
            .r0 = tuning_u16_scaled(seg->r0_ohm, 1000000.0f),
            .growth = tuning_u16_scaled(seg->resistance_growth_ratio, 10000.0f),
            .confidence = seg->soh_confidence_pct,
            .valid = seg->valid != 0u,
            .status = seg->soh_status_flags,
            .update_rejected = seg->soh_reject_flags != 0u);

        SEND_LOG(status, canbus, CAN_ID_LOG_EKF_SOH, log_ekf_soh,
            .segment = i,
            .sequence = sequence,
            .page = 1u,
            .reference_r0 = tuning_u16_scaled(seg->reference_r0_ohm, 1000000.0f),
            .r0_variance = tuning_u16_scaled(seg->r0_variance_ohm2, 1000000000000.0f),
            .reject_flags = (uint16_t)seg->soh_reject_flags);

        /* Context page 0: synchronized RAW/AVG8/IIR segment-voltage products. */
        SEND_LOG(status, canbus, CAN_ID_LOG_EKF_INPUTS, log_ekf_inputs,
            .segment = i,
            .sequence = sequence,
            .page = 0u,
            .voltage_raw = (seg->voltage_valid_flags & 0x01u) ?
                tuning_u16_scaled(seg->voltage_raw_v, 1000.0f) : UINT16_MAX,
            .voltage_avg8 = (seg->voltage_valid_flags & 0x02u) ?
                tuning_u16_scaled(seg->voltage_avg8_v, 1000.0f) : UINT16_MAX,
            .voltage_iir = (seg->voltage_valid_flags & 0x04u) ?
                tuning_u16_scaled(seg->voltage_iir_v, 1000.0f) : UINT16_MAX);

        /* Context page 1: current and feed-forward surface/core temperature. */
        SEND_LOG(status, canbus, CAN_ID_LOG_EKF_INPUTS, log_ekf_inputs,
            .segment = i,
            .sequence = sequence,
            .page = 1u,
            .pack_current = sat_i16_from_float(seg->current_a * 10.0f),
            .surface_temp = sat_i16_from_float(seg->surface_temp_c * 10.0f),
            .core_temp = sat_i16_from_float(seg->t_core_c * 10.0f));

        /* Context page 2: acquisition keys and age (10-ms units). */
        SEND_LOG(status, canbus, CAN_ID_LOG_EKF_INPUTS, log_ekf_inputs,
            .segment = i,
            .sequence = sequence,
            .page = 2u,
            .measurement_sequence = (uint16_t)seg->measurement_sequence,
            .current_sequence = (uint16_t)seg->current_sequence,
            .measurement_age = sat_u8_u32(seg->measurement_age_ms / 10u),
            .current_age = sat_u8_u32(seg->current_age_ms / 10u));

        /* Context page 3: health/counter detail. The global full estimator
         * step is already carried by 0x6BF, so the previous duplicate low16
         * segment step is replaced with the covariance-repair counter. */
        SEND_LOG(status, canbus, CAN_ID_LOG_EKF_INPUTS, log_ekf_inputs,
            .segment = i,
            .sequence = sequence,
            .page = 3u,
            .fresh_temps = sat_u8_u32(seg->fresh_temp_count),
            .model_domain = seg->model_domain_flags,
            .covariance_repairs = (uint16_t)seg->covariance_repair_count,
            .soh_accepted = seg->soh_accepted_count,
            .soh_rejected = seg->soh_rejected_count);
    }
    return status;
}

static HAL_StatusTypeDef send_tuning_meta(
    canbus_device_t *canbus,
    const ams_tuning_snapshot_t *snapshot)
{
    HAL_StatusTypeDef status = HAL_OK;
    const uint8_t sequence = (uint8_t)snapshot->snapshot_sequence;

    SEND_LOG(status, canbus, CAN_ID_LOG_TUNING, log_tuning,
        .page = 0u,
        .sequence = sequence,
        .segments = snapshot->instance_count,
        .limit_valid = snapshot->power_valid != 0u,
        .limit_authority = snapshot->power_authority_valid != 0u,
        .estimator_step = snapshot->estimator_step);

    SEND_LOG(status, canbus, CAN_ID_LOG_TUNING, log_tuning,
        .page = 1u,
        .sequence = sequence,
        .source_time = snapshot->source_tick_ms,
        .measurement_sequence = (uint16_t)snapshot->measurement_sequence);
    return status;
}

static HAL_StatusTypeDef send_tuning_acquisition_meta(
    canbus_device_t *canbus,
    const ams_tuning_snapshot_t *snapshot)
{
    if((canbus == NULL) || (snapshot == NULL))
    {
        return HAL_ERROR;
    }

    HAL_StatusTypeDef status = HAL_OK;
    const uint8_t sequence = (uint8_t)snapshot->snapshot_sequence;
    for(uint8_t i = 0u; i < snapshot->instance_count; i++)
    {
        const ams_tuning_segment_t *seg = &snapshot->segment[i];
        /* 0x6BF acquisition page: byte0 bit7 distinguishes per-segment
         * acquisition telemetry from global metadata pages 0/1. */
        SEND_LOG(status, canbus, CAN_ID_LOG_TUNING, log_tuning,
            .page = (uint8_t)(0x80u | (i & 0x0Fu)),
            .sequence = sequence,
            .start_state = seg->acquisition_state,
            .start_reason = seg->acquisition_reason,
            .start_samples = seg->acquisition_sample_count,
            .start_rejects = seg->acquisition_reject_count,
            .start_charge = tuning_u16_scaled(seg->acquisition_candidate_soc, 10000.0f));
    }
    return status;
}

static HAL_StatusTypeDef send_tuning_sop_fuse(
    canbus_device_t *canbus,
    const ams_tuning_snapshot_t *snapshot)
{
    HAL_StatusTypeDef status = HAL_OK;
    const uint8_t sequence = (uint8_t)snapshot->snapshot_sequence;
    for(uint8_t h = 0u; h < AMS_SOP_HORIZONS; h++)
    {
        const ams_tuning_sop_horizon_t *sop = &snapshot->horizon[h];
        SEND_LOG(status, canbus, CAN_ID_LOG_LIMIT_DISCHARGE, log_limit_discharge,
            .horizon = h,
            .sequence = sequence,
            .model = sat_i16_from_float(sop->raw_model_discharge_a * 10.0f),
            .after_strategy = sat_i16_from_float(sop->strategy_discharge_a * 10.0f),
            .final = sat_i16_from_float(sop->final_discharge_a * 10.0f));

        SEND_LOG(status, canbus, CAN_ID_LOG_LIMIT_CHARGE, log_limit_charge,
            .horizon = h,
            .sequence = sequence,
            .model = sat_i16_from_float(sop->raw_model_charge_a * 10.0f),
            .after_strategy = sat_i16_from_float(sop->strategy_charge_a * 10.0f),
            .final = sat_i16_from_float(sop->final_charge_a * 10.0f));

        SEND_LOG(status, canbus, CAN_ID_LOG_LIMIT_BINDING, log_limit_binding,
            .horizon = h,
            .page = 0u,
            .sequence = sequence,
            .discharge_binding = sop->discharge_binding,
            .discharge_segment = sop->discharge_segment,
            .discharge_cell = sop->discharge_cell,
            .charge_binding = sop->charge_binding,
            .charge_segment = sop->charge_segment,
            .charge_cell = sop->charge_cell);

        SEND_LOG(status, canbus, CAN_ID_LOG_LIMIT_BINDING, log_limit_binding,
            .horizon = h,
            .page = 1u,
            .sequence = sequence,
            .discharge_min_cell = tuning_u16_scaled(sop->discharge_min_cell_v, 1000.0f),
            .charge_max_cell = tuning_u16_scaled(sop->charge_max_cell_v, 1000.0f),
            .discharge_power = sat_i16_from_float(sop->discharge_power_w / 100.0f));

        /* v3 closes the charge-power/full-reason reconstruction gap. */
        SEND_LOG(status, canbus, CAN_ID_LOG_LIMIT_REASONS, log_limit_reasons,
            .horizon = h,
            .sequence = sequence,
            .charge_power = sat_i16_from_float(sop->charge_power_w / 100.0f),
            .reasons = snapshot->reason_flags);

        SEND_LOG(status, canbus, CAN_ID_LOG_FUSE_LIMIT, log_fuse_limit,
            .horizon = h,
            .valid = snapshot->fuse_valid != 0u,
            .authority_valid = snapshot->fuse_authority_valid != 0u,
            .budget_used = snapshot->fuse_budget_exhausted != 0u,
            .fuse_limit = tuning_u16_scaled(snapshot->fuse_cap_a[h], 10.0f),
            .hardware_limit = tuning_u16_scaled(snapshot->hardware_discharge_cap_a[h], 10.0f),
            .limit_reasons = (uint16_t)snapshot->reason_flags);
    }

    SEND_LOG(status, canbus, CAN_ID_LOG_FUSE, log_fuse,
        .page = 0u,
        .valid = snapshot->fuse_valid != 0u,
        .authority_valid = snapshot->fuse_authority_valid != 0u,
        .budget_used = snapshot->fuse_budget_exhausted != 0u,
        .utilization = tuning_u16_scaled(snapshot->fuse_utilization, 10000.0f),
        .temperature = sat_i16_from_float(snapshot->fuse_temperature_c * 10.0f),
        .derating = tuning_u16_scaled(snapshot->fuse_derating, 10000.0f));

    SEND_LOG(status, canbus, CAN_ID_LOG_FUSE, log_fuse,
        .page = 1u,
        .reasons_low = (uint8_t)snapshot->fuse_reason_flags,
        .effective_current = sat_i16_from_float(snapshot->fuse_effective_current_a * 10.0f),
        .equivalent_current = sat_i16_from_float(snapshot->fuse_equivalent_current_a * 10.0f),
        .melt_time = tuning_u16_scaled(snapshot->fuse_usable_melt_time_s, 10.0f));

    SEND_LOG(status, canbus, CAN_ID_LOG_FUSE, log_fuse,
        .page = 2u,
        .sequence = sequence,
        .reasons = snapshot->fuse_reason_flags,
        .typical_melt_time = tuning_u16_scaled(snapshot->fuse_typical_melt_time_s, 10.0f),
        .melt_time = tuning_u16_scaled(snapshot->fuse_usable_melt_time_s, 10.0f));
    return status;
}
#endif

#if AMS_ENABLE_TUNING_CAN
HAL_StatusTypeDef canbus_publish_tuning_fast(
    canbus_device_t *canbus,
    const ams_tuning_snapshot_t *tuning,
    bool include_sop,
    bool include_acquisition,
    uint32_t publish_tick)
{
    if((canbus == NULL) || (tuning == NULL))
    {
        return HAL_ERROR;
    }

    HAL_StatusTypeDef status = canbus_tx_build_begin(
        canbus, CANBUS_TX_BUILD_TUNING,
        canbus_tx_next_generation(canbus), publish_tick, CANBUS_TX_TAG_NONE);
    if(status != HAL_OK)
    {
        return status;
    }
    status = send_tuning_ekf_fast(canbus, tuning);
    status |= send_tuning_meta(canbus, tuning);
    if(include_acquisition)
    {
        status |= send_tuning_acquisition_meta(canbus, tuning);
    }
    if(include_sop)
    {
        status |= send_tuning_sop_fuse(canbus, tuning);
    }
    if(status == HAL_OK)
    {
        status = canbus_tx_build_commit(canbus, 0u);
    }
    else
    {
        canbus_tx_build_cancel(canbus);
    }
    return status;
}

void canbus_tuning_health_guard(app_data_t *data,
                                const canbus_device_t *canbus)
{
    if((data == NULL) || (canbus == NULL) || data->can_tuning_suppressed)
    {
        return;
    }

    uint32_t reasons = 0u;
    if(canbus->tx_scheduler.protected_deadline_miss != 0u)
    {
        reasons |= AMS_TUNING_SUPPRESS_PROTECTED_DEADLINE;
    }
    if(canbus->tx_scheduler.protected_required_latency_over_50ms != 0u)
    {
        reasons |= AMS_TUNING_SUPPRESS_PROTECTED_LATENCY;
    }
    if(canbus->tx_hal_load_error_protected_count != 0u)
    {
        reasons |= AMS_TUNING_SUPPRESS_PROTECTED_HAL;
    }
    if(data->can_task_deadline_miss_count != 0u)
    {
        reasons |= AMS_TUNING_SUPPRESS_CAN_TASK_DEADLINE;
    }
    if(data->can_busoff_fault || data->can_recover_pending ||
       canbus->tx_latched_inhibit)
    {
        reasons |= AMS_TUNING_SUPPRESS_BUS_HEALTH;
    }
    if((canbus->tx_build_overflow_count != 0u) ||
       (canbus->tx_build_class_reject_count != 0u) ||
       (canbus->tx_build_commit_reject_count != 0u))
    {
        reasons |= AMS_TUNING_SUPPRESS_BUILD_INTEGRITY;
    }
    if(reasons != 0u)
    {
        data->can_tuning_suppressed = true;
        data->can_tuning_suppression_reason_mask |= reasons;
        sat_count(&data->can_tuning_suppression_count);
    }
}
#endif
