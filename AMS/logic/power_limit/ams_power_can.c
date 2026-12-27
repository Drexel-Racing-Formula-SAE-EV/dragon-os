/* ams_power_can.c - see ams_power_can.h. Author: Mahad Faisal* (2026) */
#include "logic/power_limit/ams_power_can.h"
#include "can/generated/ams_ecu_messages.h"
#include "platform/lib/crc.h"

#include <math.h>
#include <string.h>

static uint16_t sat_u16(float value)
{
    if(!isfinite(value) || (value <= 0.0f))
    {
        return 0u;
    }
    if(value >= 65535.0f)
    {
        return UINT16_MAX;
    }
    return (uint16_t)(value + 0.5f);
}

static uint8_t sat_u8(float value)
{
    if(!isfinite(value) || (value <= 0.0f))
    {
        return 0u;
    }
    if(value >= 255.0f)
    {
        return UINT8_MAX;
    }
    return (uint8_t)(value + 0.5f);
}

static bool snapshot_fresh(const ams_power_can_snapshot_t *snapshot,
                           uint32_t now_ms)
{
    return (snapshot != NULL) && (snapshot->generation != 0u) &&
           (snapshot->valid != 0u) && (snapshot->authority_valid != 0u) &&
           ((uint32_t)(now_ms - snapshot->solve_timestamp_ms) <=
            AMS_POWER_CAN_MAX_AGE_MS) &&
           ((uint32_t)(now_ms - snapshot->measurement_timestamp_ms) <=
            AMS_POWER_CAN_MAX_AGE_MS);
}

uint8_t ams_power_can_crc8(uint16_t can_id, const uint8_t payload[7])
{
    return (payload == NULL) ? 0u : crc8_j1850_frame(can_id, payload, 7u);
}

bool ams_power_can_frame_valid(uint16_t can_id, const uint8_t payload[8])
{
    if(payload == NULL)
    {
        return false;
    }
    if((can_id != AMS_POWER_CAN_DCL_ID) &&
       (can_id != AMS_POWER_CAN_CCL_ID) &&
       (can_id != AMS_POWER_CAN_SOH_ID) &&
       (can_id != AMS_POWER_CAN_ENVELOPE_ID) &&
       (can_id != AMS_POWER_CAN_STRATEGY_ID) &&
       (can_id != AMS_POWER_CAN_BINDINGS_ID))
    {
        return false;
    }
    if((payload[0] >> 4u) != AMS_POWER_CAN_PROTOCOL_VERSION)
    {
        return false;
    }
    return payload[7] == ams_power_can_crc8(can_id, payload);
}

static void encode_limit(const ams_power_can_snapshot_t *snapshot,
                         uint8_t counter,
                         uint32_t now_ms,
                         bool discharge,
                         uint8_t payload[8])
{
    const bool fresh = snapshot_fresh(snapshot, now_ms);
    const bool inhibited = (snapshot == NULL) ||
        (discharge ?
         ((snapshot->reason_flags & AMS_SOP_REASON_DISCHARGE_INHIBITED) != 0u) :
         ((snapshot->reason_flags &
           (AMS_SOP_REASON_REGEN_INHIBITED |
            AMS_SOP_REASON_CHARGE_INHIBITED)) != 0u));
    const float current_a = (fresh && !inhibited) ?
        (discharge ? snapshot->discharge_current_a[1] :
                     -snapshot->charge_current_a[1]) : 0.0f;
    const float power_w = (fresh && !inhibited) ?
        (discharge ? snapshot->discharge_power_w_1s :
                     snapshot->charge_power_w_1s) : 0.0f;
    const uint8_t binding = (snapshot != NULL) ?
        (discharge ? snapshot->discharge_binding[1] :
                     snapshot->charge_binding[1]) :
        (uint8_t)AMS_SOP_BIND_INVALID_INPUT;
    uint8_t segment = (snapshot != NULL) ?
        (discharge ? snapshot->discharge_limiting_segment[1] :
                     snapshot->charge_limiting_segment[1]) :
        AMS_SOP_INVALID_INDEX;
    const uint32_t reason = (snapshot != NULL) ? snapshot->reason_flags : 0u;
    const can_discharge_limit_t limit = {
        .version = AMS_POWER_CAN_PROTOCOL_VERSION,
        .counter = counter,
        .valid = fresh,
        .authority_valid = fresh,
        .capacity_prior = (reason & AMS_SOP_REASON_SOH_CAPACITY_PRIOR) != 0u,
        .resistance_prior = (reason & AMS_SOP_REASON_SOH_RESISTANCE_PRIOR) != 0u,
        .ambient_proxy = (reason & AMS_SOP_REASON_AMBIENT_PROXY) != 0u,
        .slewed = (reason & AMS_SOP_REASON_LIMIT_SLEWED) != 0u,
        .direction_inhibit = inhibited,
        .fallback = !fresh,
        .current = sat_u16(current_a * 10.0f),
        .power = sat_u16(power_w / 10.0f),
        .binding = binding,
        .segment = (segment < AMS_SOP_SEGMENTS) ? segment : 0x0Fu,
    };
    if(discharge) can_discharge_limit_pack(&limit, payload);
    else can_charge_limit_pack(&limit, payload);
}

void ams_power_can_encode_dcl(const ams_power_can_snapshot_t *snapshot,
                              uint8_t counter,
                              uint32_t now_ms,
                              uint8_t payload[8])
{
    encode_limit(snapshot, counter, now_ms, true, payload);
}

void ams_power_can_encode_ccl(const ams_power_can_snapshot_t *snapshot,
                              uint8_t counter,
                              uint32_t now_ms,
                              uint8_t payload[8])
{
    encode_limit(snapshot, counter, now_ms, false, payload);
}

void ams_power_can_encode_soh(const ams_power_can_snapshot_t *snapshot,
                              uint8_t counter,
                              uint32_t now_ms,
                              uint8_t payload[8])
{
    const bool fresh = snapshot_fresh(snapshot, now_ms);
    can_health_estimate_t health = {
        .version = AMS_POWER_CAN_PROTOCOL_VERSION,
        .counter = counter,
    };
    if(snapshot != NULL)
    {
        const float resistance_health =
            (snapshot->resistance_growth_upper > 0.0f) ?
            1.0f / snapshot->resistance_growth_upper : 0.0f;
        const float combined = (snapshot->capacity_soh_lower <
                                resistance_health) ?
            snapshot->capacity_soh_lower : resistance_health;
        health.capacity = sat_u8(snapshot->capacity_soh * 100.0f);
        health.capacity_lower = sat_u8(snapshot->capacity_soh_lower * 100.0f);
        health.resistance_growth = sat_u8(snapshot->resistance_growth_upper * 100.0f);
        health.combined = sat_u8(combined * 100.0f);
        health.capacity_confidence = snapshot->capacity_confidence_pct;
        health.resistance_confidence = snapshot->resistance_confidence_pct;
        health.capacity_valid = fresh && (snapshot->capacity_valid != 0u);
        health.resistance_valid = fresh && (snapshot->resistance_valid != 0u);
    }
    can_health_estimate_pack(&health, payload);
}

void ams_power_can_encode_envelope(const ams_power_can_snapshot_t *snapshot,
                                   uint8_t counter,
                                   uint32_t now_ms,
                                   uint8_t payload[8])
{
    can_envelope_t envelope = {
        .version = AMS_POWER_CAN_PROTOCOL_VERSION,
        .counter = counter,
    };
    if(snapshot_fresh(snapshot, now_ms))
    {
        envelope.discharge_100ms = sat_u8(snapshot->discharge_current_a[0]);
        envelope.discharge_10s = sat_u8(snapshot->discharge_current_a[2]);
        envelope.discharge_30s = sat_u8(snapshot->discharge_current_a[3]);
        envelope.charge_100ms = sat_u8(-snapshot->charge_current_a[0]);
        envelope.charge_10s = sat_u8(-snapshot->charge_current_a[2]);
        envelope.charge_30s = sat_u8(-snapshot->charge_current_a[3]);
    }
    can_envelope_pack(&envelope, payload);
}

static uint8_t binding_nibble(uint8_t binding)
{
    return (binding <= (uint8_t)AMS_SOP_BIND_MISSION_PROFILE) ?
        binding : (uint8_t)AMS_SOP_BIND_INVALID_INPUT;
}

static uint8_t segment_nibble(uint8_t segment)
{
    return (segment < AMS_SOP_SEGMENTS) ? segment : 0x0Fu;
}

void ams_power_can_encode_strategy(const ams_power_can_snapshot_t *snapshot,
                                   uint8_t counter,
                                   uint32_t now_ms,
                                   uint8_t payload[8])
{
    const bool fresh = snapshot_fresh(snapshot, now_ms);
    can_strategy_t strategy = {
        .version = AMS_POWER_CAN_PROTOCOL_VERSION,
        .counter = counter,
    };
    if(snapshot != NULL)
    {
        strategy.mission_profile = snapshot->mission_profile;
        strategy.mission_horizon = snapshot->mission_horizon_index;
        strategy.thermal_ready = fresh && (snapshot->thermal_ready != 0u);
        strategy.fuse_authority_valid = fresh && (snapshot->fuse_authority_valid != 0u);
        strategy.limp = snapshot->limp_latched != 0u;
        strategy.mission_fallback =
            !fresh || ((snapshot->reason_flags & AMS_SOP_REASON_MISSION_FALLBACK) != 0u);
        strategy.fuse_use = sat_u8(snapshot->fuse_utilization * 100.0f);
        strategy.min_core_temp = sat_u8(snapshot->minimum_core_temp_c + 40.0f);
        strategy.energy_to_target = sat_u16(snapshot->thermal_energy_to_target_wh * 10.0f);
        strategy.r0_progress = (snapshot->r0_bootstrap_progress_pct <= 100u) ?
            snapshot->r0_bootstrap_progress_pct : 100u;
    }
    can_strategy_pack(&strategy, payload);
}

void ams_power_can_encode_bindings(const ams_power_can_snapshot_t *snapshot,
                                   uint8_t counter,
                                   uint32_t now_ms,
                                   uint8_t payload[8])
{
    const bool fresh = snapshot_fresh(snapshot, now_ms);
    /* An all-invalid map is safer than stale metadata. */
    const can_bindings_t bindings = {
        .version = AMS_POWER_CAN_PROTOCOL_VERSION,
        .counter = counter,
        .discharge_100ms = fresh ?
            binding_nibble(snapshot->discharge_binding[0]) : AMS_SOP_BIND_INVALID_INPUT,
        .discharge_10s = fresh ?
            binding_nibble(snapshot->discharge_binding[2]) : AMS_SOP_BIND_INVALID_INPUT,
        .discharge_30s = fresh ?
            binding_nibble(snapshot->discharge_binding[3]) : AMS_SOP_BIND_INVALID_INPUT,
        .charge_100ms = fresh ?
            binding_nibble(snapshot->charge_binding[0]) : AMS_SOP_BIND_INVALID_INPUT,
        .charge_10s = fresh ?
            binding_nibble(snapshot->charge_binding[2]) : AMS_SOP_BIND_INVALID_INPUT,
        .charge_30s = fresh ?
            binding_nibble(snapshot->charge_binding[3]) : AMS_SOP_BIND_INVALID_INPUT,
        .discharge_segment_100ms = fresh ?
            segment_nibble(snapshot->discharge_limiting_segment[0]) : 0x0Fu,
        .discharge_segment_10s = fresh ?
            segment_nibble(snapshot->discharge_limiting_segment[2]) : 0x0Fu,
        .discharge_segment_30s = fresh ?
            segment_nibble(snapshot->discharge_limiting_segment[3]) : 0x0Fu,
        .charge_segment_100ms = fresh ?
            segment_nibble(snapshot->charge_limiting_segment[0]) : 0x0Fu,
        .charge_segment_10s = fresh ?
            segment_nibble(snapshot->charge_limiting_segment[2]) : 0x0Fu,
        .charge_segment_30s = fresh ?
            segment_nibble(snapshot->charge_limiting_segment[3]) : 0x0Fu,
    };
    can_bindings_pack(&bindings, payload);
}

bool ams_power_can_decode_limit(uint16_t can_id,
                                const uint8_t payload[8],
                                ams_power_can_limit_t *limit)
{
    if((limit == NULL) ||
       ((can_id != AMS_POWER_CAN_DCL_ID) &&
        (can_id != AMS_POWER_CAN_CCL_ID)) ||
       !ams_power_can_frame_valid(can_id, payload))
    {
        return false;
    }

    can_discharge_limit_t frame;
    if(can_id == AMS_POWER_CAN_DCL_ID) can_discharge_limit_unpack(payload, &frame);
    else can_charge_limit_unpack(payload, &frame);

    memset(limit, 0, sizeof(*limit));
    limit->counter = frame.counter;
    limit->flags = payload[1];
    limit->current_limit_a = (float)frame.current / 10.0f;
    limit->power_limit_w = (float)frame.power * 10.0f;
    limit->binding = frame.binding;
    limit->limiting_segment = frame.segment;
    return true;
}

bool ams_power_can_decode_soh(const uint8_t payload[8],
                              ams_power_can_soh_t *soh)
{
    if((soh == NULL) ||
       !ams_power_can_frame_valid(AMS_POWER_CAN_SOH_ID, payload))
    {
        return false;
    }
    can_health_estimate_t frame;
    can_health_estimate_unpack(payload, &frame);

    memset(soh, 0, sizeof(*soh));
    soh->counter = frame.counter;
    soh->capacity_soh = (float)frame.capacity / 100.0f;
    soh->capacity_soh_lower = (float)frame.capacity_lower / 100.0f;
    soh->resistance_growth_upper = (float)frame.resistance_growth / 100.0f;
    soh->combined_soh = (float)frame.combined / 100.0f;
    soh->capacity_confidence_pct = frame.capacity_confidence;
    soh->resistance_confidence_pct = frame.resistance_confidence;
    soh->capacity_valid = frame.capacity_valid;
    soh->resistance_valid = frame.resistance_valid;
    return true;
}

bool ams_power_can_decode_envelope(const uint8_t payload[8],
                                   ams_power_can_envelope_t *envelope)
{
    if((envelope == NULL) ||
       !ams_power_can_frame_valid(AMS_POWER_CAN_ENVELOPE_ID, payload))
    {
        return false;
    }
    can_envelope_t frame;
    can_envelope_unpack(payload, &frame);

    memset(envelope, 0, sizeof(*envelope));
    envelope->counter = frame.counter;
    envelope->discharge_constant_current_a[AMS_POWER_CAN_HORIZON_0P1_S] =
        (float)frame.discharge_100ms;
    envelope->discharge_constant_current_a[AMS_POWER_CAN_HORIZON_10_S] =
        (float)frame.discharge_10s;
    envelope->discharge_constant_current_a[AMS_POWER_CAN_HORIZON_30_S] =
        (float)frame.discharge_30s;
    envelope->charge_constant_current_a[AMS_POWER_CAN_HORIZON_0P1_S] =
        (float)frame.charge_100ms;
    envelope->charge_constant_current_a[AMS_POWER_CAN_HORIZON_10_S] =
        (float)frame.charge_10s;
    envelope->charge_constant_current_a[AMS_POWER_CAN_HORIZON_30_S] =
        (float)frame.charge_30s;
    return true;
}

bool ams_power_can_decode_strategy(const uint8_t payload[8],
                                   ams_power_can_strategy_t *strategy)
{
    if((strategy == NULL) ||
       !ams_power_can_frame_valid(AMS_POWER_CAN_STRATEGY_ID, payload))
    {
        return false;
    }
    can_strategy_t frame;
    can_strategy_unpack(payload, &frame);

    memset(strategy, 0, sizeof(*strategy));
    strategy->counter = frame.counter;
    strategy->mission_profile = frame.mission_profile;
    strategy->mission_horizon_index = frame.mission_horizon;
    strategy->thermal_ready = frame.thermal_ready;
    strategy->fuse_authority_valid = frame.fuse_authority_valid;
    strategy->limp_latched = frame.limp;
    strategy->request_fallback = frame.mission_fallback;
    strategy->fuse_utilization = (float)frame.fuse_use / 100.0f;
    strategy->minimum_core_temp_c = (float)frame.min_core_temp - 40.0f;
    strategy->thermal_energy_to_target_wh = (float)frame.energy_to_target / 10.0f;
    strategy->r0_bootstrap_progress_pct = frame.r0_progress;
    return (strategy->mission_profile <= (uint8_t)AMS_MISSION_LIMP_HOME) &&
           (strategy->r0_bootstrap_progress_pct <= 100u);
}

bool ams_power_can_decode_bindings(const uint8_t payload[8],
                                   ams_power_can_bindings_t *bindings)
{
    if((bindings == NULL) ||
       !ams_power_can_frame_valid(AMS_POWER_CAN_BINDINGS_ID, payload))
    {
        return false;
    }

    can_bindings_t frame;
    can_bindings_unpack(payload, &frame);
    const uint8_t packed_binding[6] = {
        frame.discharge_100ms, frame.discharge_10s, frame.discharge_30s,
        frame.charge_100ms, frame.charge_10s, frame.charge_30s
    };
    const uint8_t packed_segment[6] = {
        frame.discharge_segment_100ms, frame.discharge_segment_10s, frame.discharge_segment_30s,
        frame.charge_segment_100ms, frame.charge_segment_10s, frame.charge_segment_30s
    };

    for(uint8_t index = 0u; index < 6u; index++)
    {
        if((packed_binding[index] > (uint8_t)AMS_SOP_BIND_MISSION_PROFILE) ||
           !((packed_segment[index] < AMS_SOP_SEGMENTS) ||
             (packed_segment[index] == 0x0Fu)))
        {
            return false;
        }
    }

    memset(bindings, 0, sizeof(*bindings));
    bindings->counter = frame.counter;
    bindings->discharge_binding[AMS_POWER_CAN_HORIZON_0P1_S] =
        packed_binding[0];
    bindings->discharge_binding[AMS_POWER_CAN_HORIZON_10_S] =
        packed_binding[1];
    bindings->discharge_binding[AMS_POWER_CAN_HORIZON_30_S] =
        packed_binding[2];
    bindings->charge_binding[AMS_POWER_CAN_HORIZON_0P1_S] =
        packed_binding[3];
    bindings->charge_binding[AMS_POWER_CAN_HORIZON_10_S] =
        packed_binding[4];
    bindings->charge_binding[AMS_POWER_CAN_HORIZON_30_S] =
        packed_binding[5];
    bindings->discharge_limiting_segment[AMS_POWER_CAN_HORIZON_0P1_S] =
        packed_segment[0];
    bindings->discharge_limiting_segment[AMS_POWER_CAN_HORIZON_10_S] =
        packed_segment[1];
    bindings->discharge_limiting_segment[AMS_POWER_CAN_HORIZON_30_S] =
        packed_segment[2];
    bindings->charge_limiting_segment[AMS_POWER_CAN_HORIZON_0P1_S] =
        packed_segment[3];
    bindings->charge_limiting_segment[AMS_POWER_CAN_HORIZON_10_S] =
        packed_segment[4];
    bindings->charge_limiting_segment[AMS_POWER_CAN_HORIZON_30_S] =
        packed_segment[5];
    return true;
}

