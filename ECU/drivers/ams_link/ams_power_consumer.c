/* ams_power_consumer.c - see ams_power_consumer.h. Author: Mahad Faisal* (2026) */
#include "drivers/ams_link/ams_power_consumer.h"
#include "can/generated/ams_ecu_messages.h"
#include "config/ecu_config.h"
#include "platform/lib/crc.h"

#include <string.h>

#define DER26_POWER_FULL_MASK 0x0Fu

static bool core_id(uint16_t can_id)
{
    return (can_id >= DER26_POWER_DCL_ID) &&
           (can_id <= DER26_POWER_ENVELOPE_ID);
}

static bool advisory_id(uint16_t can_id)
{
    return (can_id == DER26_POWER_STRATEGY_ID) ||
           (can_id == DER26_POWER_BINDINGS_ID);
}

static uint8_t frame_slot(uint16_t can_id)
{
    return (uint8_t)(can_id - DER26_POWER_DCL_ID);
}

/* Shortest modular distance between two 32-bit millisecond timestamps.
 * All accepted freshness and bundle-skew windows are far below INT32_MAX,
 * so this remains unambiguous across the system-tick wrap boundary. */
static uint32_t tick_distance_ms(uint32_t a, uint32_t b)
{
    uint32_t a_to_b = a - b;
    uint32_t b_to_a = b - a;
    return (a_to_b < b_to_a) ? a_to_b : b_to_a;
}

static bool segment_nibble_valid(uint8_t segment)
{
    return (segment < ECU_AMS_SEGMENT_COUNT) || (segment == 0x0Fu);
}

uint8_t der26_power_crc8(uint16_t can_id, const uint8_t payload[7])
{
    return (payload == NULL) ? 0u : crc8_j1850_frame(can_id, payload, 7u);
}

bool der26_mission_request_encode(uint8_t profile,
                                  uint8_t counter,
                                  bool stationary_confirmed,
                                  uint8_t payload[8])
{
    if((payload == NULL) || (profile > DER26_MISSION_LIMP_HOME))
    {
        return false;
    }

    const can_mission_request_t request = {
        .version = DER26_MISSION_PROTOCOL_VERSION,
        .counter = counter,
        .profile = profile,
        .stationary = stationary_confirmed,
    };
    can_mission_request_pack(&request, payload);
    return true;
}

void der26_power_consumer_init(der26_power_consumer_t *consumer)
{
    if(consumer != NULL)
    {
        memset(consumer, 0, sizeof(*consumer));
    }
}

static bool active_bundle_fresh(const der26_power_consumer_t *consumer,
                                uint32_t now_ms);

static void invalidate_transport(der26_power_consumer_t *consumer)
{
    consumer->active_valid = 0u;
    consumer->good_bundle_streak = 0u;
    consumer->stage_active = 0u;
    consumer->stage_mask = 0u;
}

static bool direction_valid(uint8_t flags)
{
    const uint8_t required = DER26_POWER_FLAG_VALID |
                             DER26_POWER_FLAG_AUTHORITY_VALID;
    return ((flags & required) == required) &&
           ((flags & (DER26_POWER_FLAG_DIRECTION_INHIBIT |
                      DER26_POWER_FLAG_FALLBACK)) == 0u);
}

static bool limit_frame_semantic_valid(uint16_t can_id,
                                       const uint8_t payload[8])
{
    can_discharge_limit_t limit;   /* both limits have the same fields */
    can_discharge_limit_unpack(payload, &limit);
    const uint16_t current_max = (can_id == DER26_POWER_DCL_ID) ?
        DER26_POWER_DCL_MAX_DA : DER26_POWER_CCL_MAX_DA;
    const uint16_t power_max = (can_id == DER26_POWER_DCL_ID) ?
        DER26_POWER_DPL_MAX_10W : DER26_POWER_CPL_MAX_10W;

    if((limit.valid != limit.authority_valid) || (limit.valid && limit.fallback) ||
       (limit.current > current_max) || (limit.power > power_max) ||
       (limit.binding > DER26_POWER_BINDING_MAX) ||
       !segment_nibble_valid(limit.segment))
    {
        return false;
    }
    if((!limit.valid || limit.direction_inhibit || limit.fallback) &&
       ((limit.current != 0u) || (limit.power != 0u)))
    {
        return false;
    }
    return true;
}

static bool soh_frame_semantic_valid(const uint8_t payload[8])
{
    can_health_estimate_t soh;
    can_health_estimate_unpack(payload, &soh);

    if((soh.capacity > 110u) || (soh.capacity_lower > 100u) ||
       (soh.combined > 100u) ||
       (soh.capacity_confidence > 100u) ||
       (soh.resistance_confidence > 100u))
    {
        return false;
    }
    if(soh.capacity_valid &&
       ((soh.capacity < 50u) || (soh.capacity_lower < 50u) ||
        (soh.capacity_lower > soh.capacity)))
    {
        return false;
    }
    if(soh.resistance_valid && (soh.resistance_growth < 100u))
    {
        return false;
    }
    return true;
}

static bool envelope_frame_semantic_valid(const uint8_t payload[8])
{
    can_envelope_t e;
    can_envelope_unpack(payload, &e);
    return (e.discharge_100ms <= (DER26_POWER_DCL_MAX_DA / 10u)) &&
           (e.discharge_10s <= (DER26_POWER_DCL_MAX_DA / 10u)) &&
           (e.discharge_30s <= (DER26_POWER_DCL_MAX_DA / 10u)) &&
           (e.charge_100ms <= (DER26_POWER_CCL_MAX_DA / 10u)) &&
           (e.charge_10s <= (DER26_POWER_CCL_MAX_DA / 10u)) &&
           (e.charge_30s <= (DER26_POWER_CCL_MAX_DA / 10u)) &&
           (e.discharge_100ms >= e.discharge_10s) && (e.discharge_10s >= e.discharge_30s) &&
           (e.charge_100ms >= e.charge_10s) && (e.charge_10s >= e.charge_30s);
}

static bool core_frame_semantic_valid(uint16_t can_id,
                                      const uint8_t payload[8])
{
    if((can_id == DER26_POWER_DCL_ID) ||
       (can_id == DER26_POWER_CCL_ID))
    {
        return limit_frame_semantic_valid(can_id, payload);
    }
    if(can_id == DER26_POWER_SOH_ID)
    {
        return soh_frame_semantic_valid(payload);
    }
    return envelope_frame_semantic_valid(payload);
}

static bool strategy_semantic_valid(const can_strategy_t *strategy)
{
    return (strategy->mission_profile <= DER26_MISSION_LIMP_HOME) &&
           (strategy->mission_horizon <= 3u) &&
           (strategy->r0_progress <= 100u);
}

static bool bindings_semantic_valid(const can_bindings_t *b)
{
    const uint8_t binding[6] = {
        b->discharge_100ms, b->discharge_10s, b->discharge_30s,
        b->charge_100ms, b->charge_10s, b->charge_30s
    };
    const uint8_t segment[6] = {
        b->discharge_segment_100ms, b->discharge_segment_10s, b->discharge_segment_30s,
        b->charge_segment_100ms, b->charge_segment_10s, b->charge_segment_30s
    };

    for(uint8_t index = 0u; index < 6u; index++)
    {
        if((binding[index] > DER26_POWER_BINDING_MAX) ||
           !segment_nibble_valid(segment[index]))
        {
            return false;
        }
    }
    return true;
}

static bool bundle_semantic_valid(const can_discharge_limit_t *dcl,
                                  const can_charge_limit_t *ccl,
                                  const can_envelope_t *envelope)
{
    /* Byte quantization allows a 0.5 A tolerance around the higher-resolution
     * active scalar.  0.1 s must be >= active scalar and 10 s must be <= it. */
    return (((uint32_t)envelope->discharge_100ms * 10u + 5u) >= dcl->current) &&
           (((uint32_t)envelope->discharge_10s * 10u) <= (dcl->current + 5u)) &&
           (((uint32_t)envelope->charge_100ms * 10u + 5u) >= ccl->current) &&
           (((uint32_t)envelope->charge_10s * 10u) <= (ccl->current + 5u));
}

static bool complete_bundle(der26_power_consumer_t *consumer,
                            uint32_t now_ms)
{
    const uint8_t dcl_flags = consumer->payload[0][1];
    const uint8_t ccl_flags = consumer->payload[1][1];
    can_discharge_limit_t dcl;
    can_charge_limit_t ccl;
    can_health_estimate_t soh;
    can_envelope_t envelope;
    der26_power_immediate_authority_t immediate;
    der26_power_feasibility_envelope_t feasibility;
    der26_power_soh_t decoded_soh;
    memset(&immediate, 0, sizeof(immediate));
    memset(&feasibility, 0, sizeof(feasibility));
    memset(&decoded_soh, 0, sizeof(decoded_soh));

    can_discharge_limit_unpack(consumer->payload[0], &dcl);
    can_charge_limit_unpack(consumer->payload[1], &ccl);
    can_health_estimate_unpack(consumer->payload[2], &soh);
    can_envelope_unpack(consumer->payload[3], &envelope);
    if(!bundle_semantic_valid(&dcl, &ccl, &envelope))
    {
        consumer->semantic_error_count++;
        invalidate_transport(consumer);
        return false;
    }

    immediate.counter = consumer->stage_counter;
    immediate.received_ms = now_ms;
    immediate.discharge.flags = dcl_flags;
    immediate.charge_regen.flags = ccl_flags;
    immediate.discharge.binding = dcl.binding;
    immediate.discharge.limiting_segment = dcl.segment;
    immediate.charge_regen.binding = ccl.binding;
    immediate.charge_regen.limiting_segment = ccl.segment;
    immediate.discharge.authorized = direction_valid(dcl_flags) ? 1u : 0u;
    immediate.charge_regen.authorized = direction_valid(ccl_flags) ? 1u : 0u;
    if(immediate.discharge.authorized != 0u)
    {
        immediate.discharge.current_limit_a =
            (float)dcl.current / 10.0f;
        immediate.discharge.power_limit_w =
            (float)dcl.power * 10.0f;
    }
    if(immediate.charge_regen.authorized != 0u)
    {
        immediate.charge_regen.current_limit_a =
            (float)ccl.current / 10.0f;
        immediate.charge_regen.power_limit_w =
            (float)ccl.power * 10.0f;
    }

    decoded_soh.counter = consumer->stage_counter;
    decoded_soh.received_ms = now_ms;
    decoded_soh.capacity_soh = (float)soh.capacity / 100.0f;
    decoded_soh.capacity_soh_lower = (float)soh.capacity_lower / 100.0f;
    decoded_soh.resistance_growth_upper = (float)soh.resistance_growth / 100.0f;
    decoded_soh.combined_soh = (float)soh.combined / 100.0f;
    decoded_soh.capacity_confidence_pct = soh.capacity_confidence;
    decoded_soh.resistance_confidence_pct = soh.resistance_confidence;
    decoded_soh.capacity_valid = soh.capacity_valid ? 1u : 0u;
    decoded_soh.resistance_valid = soh.resistance_valid ? 1u : 0u;

    feasibility.counter = consumer->stage_counter;
    feasibility.received_ms = now_ms;
    feasibility.discharge_constant_current_feasible_a[DER26_POWER_HORIZON_0P1_S] =
        (float)envelope.discharge_100ms;
    feasibility.discharge_constant_current_feasible_a[DER26_POWER_HORIZON_10_S] =
        (float)envelope.discharge_10s;
    feasibility.discharge_constant_current_feasible_a[DER26_POWER_HORIZON_30_S] =
        (float)envelope.discharge_30s;
    feasibility.charge_constant_current_feasible_a[DER26_POWER_HORIZON_0P1_S] =
        (float)envelope.charge_100ms;
    feasibility.charge_constant_current_feasible_a[DER26_POWER_HORIZON_10_S] =
        (float)envelope.charge_10s;
    feasibility.charge_constant_current_feasible_a[DER26_POWER_HORIZON_30_S] =
        (float)envelope.charge_30s;

    if(consumer->complete_seen != 0u)
    {
        const uint8_t expected =
            (uint8_t)((consumer->last_complete_counter + 1u) & 0x0Fu);
        if(consumer->stage_counter != expected)
        {
            consumer->counter_error_count++;
            consumer->good_bundle_streak = 0u;
        }
    }
    consumer->last_complete_counter = consumer->stage_counter;
    consumer->complete_seen = 1u;
    if(consumer->good_bundle_streak < UINT8_MAX)
    {
        consumer->good_bundle_streak++;
    }
    consumer->accepted_bundle_count++;
    /* Two good bundles in a row are needed to gain authority. Once held, a gap
     * shorter than the maximum age does not take it away. */
    const bool still_held = active_bundle_fresh(consumer, now_ms);
    consumer->last_complete_ms = now_ms;
    consumer->active_immediate = immediate;
    consumer->active_envelope = feasibility;
    consumer->active_soh = decoded_soh;
    consumer->active_valid =
        (still_held ||
         (consumer->good_bundle_streak >= DER26_POWER_REQUIRED_GOOD_BUNDLES)) ?
            1u : 0u;
    consumer->stage_active = 0u;
    consumer->stage_mask = 0u;
    return true;
}

static bool ingest_strategy(der26_power_consumer_t *consumer,
                            const uint8_t payload[8],
                            uint32_t now_ms)
{
    can_strategy_t strategy;
    can_strategy_unpack(payload, &strategy);
    if(!strategy_semantic_valid(&strategy))
    {
        consumer->advisory_semantic_error_count++;
        return false;
    }

    der26_power_resource_state_t resource;
    memset(&resource, 0, sizeof(resource));
    resource.counter = strategy.counter;
    resource.received_ms = now_ms;
    resource.mission_profile = strategy.mission_profile;
    resource.mission_horizon_index = strategy.mission_horizon;
    resource.thermal_ready = strategy.thermal_ready ? 1u : 0u;
    resource.fuse_authority_valid = strategy.fuse_authority_valid ? 1u : 0u;
    resource.limp_latched = strategy.limp ? 1u : 0u;
    resource.mission_fallback = strategy.mission_fallback ? 1u : 0u;
    resource.fuse_utilization = (float)strategy.fuse_use / 100.0f;
    resource.minimum_core_temp_c = (float)strategy.min_core_temp - 40.0f;
    resource.thermal_energy_to_target_wh =
        (float)strategy.energy_to_target / 10.0f;
    resource.r0_bootstrap_progress_pct = strategy.r0_progress;
    resource.valid = 1u;
    consumer->resource = resource;
    return true;
}

static bool ingest_bindings(der26_power_consumer_t *consumer,
                            const uint8_t payload[8],
                            uint32_t now_ms)
{
    can_bindings_t bindings;
    can_bindings_unpack(payload, &bindings);
    if(!bindings_semantic_valid(&bindings))
    {
        consumer->advisory_semantic_error_count++;
        return false;
    }

    der26_power_binding_metadata_t metadata;
    memset(&metadata, 0, sizeof(metadata));
    metadata.counter = bindings.counter;
    metadata.received_ms = now_ms;
    metadata.valid = 1u;

    metadata.discharge_binding[DER26_POWER_HORIZON_0P1_S] = bindings.discharge_100ms;
    metadata.discharge_binding[DER26_POWER_HORIZON_10_S] = bindings.discharge_10s;
    metadata.discharge_binding[DER26_POWER_HORIZON_30_S] = bindings.discharge_30s;
    metadata.charge_binding[DER26_POWER_HORIZON_0P1_S] = bindings.charge_100ms;
    metadata.charge_binding[DER26_POWER_HORIZON_10_S] = bindings.charge_10s;
    metadata.charge_binding[DER26_POWER_HORIZON_30_S] = bindings.charge_30s;
    metadata.discharge_limiting_segment[DER26_POWER_HORIZON_0P1_S] = bindings.discharge_segment_100ms;
    metadata.discharge_limiting_segment[DER26_POWER_HORIZON_10_S] = bindings.discharge_segment_10s;
    metadata.discharge_limiting_segment[DER26_POWER_HORIZON_30_S] = bindings.discharge_segment_30s;
    metadata.charge_limiting_segment[DER26_POWER_HORIZON_0P1_S] = bindings.charge_segment_100ms;
    metadata.charge_limiting_segment[DER26_POWER_HORIZON_10_S] = bindings.charge_segment_10s;
    metadata.charge_limiting_segment[DER26_POWER_HORIZON_30_S] = bindings.charge_segment_30s;

    consumer->binding_metadata = metadata;
    return true;
}

static void invalidate_advisory(der26_power_consumer_t *consumer,
                                uint16_t can_id)
{
    if(can_id == DER26_POWER_STRATEGY_ID)
    {
        consumer->resource.valid = 0u;
    }
    else
    {
        consumer->binding_metadata.valid = 0u;
    }
}

static bool ingest_advisory(der26_power_consumer_t *consumer,
                            uint16_t can_id,
                            bool extended,
                            bool remote,
                            uint8_t dlc,
                            const uint8_t payload[8],
                            uint32_t now_ms)
{
    /* A newly received bad advisory must not leave an older same-counter
     * advisory visible after modulo-16 wrap or retransmission.  Invalidate
     * only that optional channel; scalar DCL/CCL authority remains intact. */
    invalidate_advisory(consumer, can_id);

    if(extended || remote || (dlc != 8u))
    {
        consumer->advisory_malformed_count++;
        return false;
    }
    if((payload[0] >> 4u) != DER26_POWER_PROTOCOL_VERSION)
    {
        consumer->advisory_version_error_count++;
        return false;
    }
    if(payload[7] != der26_power_crc8(can_id, payload))
    {
        consumer->advisory_crc_error_count++;
        return false;
    }

    return (can_id == DER26_POWER_STRATEGY_ID) ?
        ingest_strategy(consumer, payload, now_ms) :
        ingest_bindings(consumer, payload, now_ms);
}

void der26_power_consumer_invalidate_id(der26_power_consumer_t *consumer,
                                         uint16_t can_id)
{
    if(consumer == NULL)
    {
        return;
    }

    if(core_id(can_id))
    {
        consumer->malformed_count++;
        invalidate_transport(consumer);
    }
    else if(advisory_id(can_id))
    {
        consumer->advisory_malformed_count++;
        invalidate_advisory(consumer, can_id);
    }
}

bool der26_power_consumer_ingest(der26_power_consumer_t *consumer,
                                 uint16_t can_id,
                                 bool extended,
                                 bool remote,
                                 uint8_t dlc,
                                 const uint8_t payload[8],
                                 uint32_t now_ms)
{
    if((consumer == NULL) || (payload == NULL))
    {
        return false;
    }
    if(advisory_id(can_id))
    {
        /* Advisory corruption cannot revoke an already valid scalar DCL/CCL
         * bundle.  The advisory getter simply remains unavailable. */
        return ingest_advisory(consumer, can_id, extended, remote, dlc,
                               payload, now_ms);
    }
    if(!core_id(can_id))
    {
        return false;
    }
    if(extended || remote || (dlc != 8u))
    {
        consumer->malformed_count++;
        invalidate_transport(consumer);
        return false;
    }
    if((payload[0] >> 4u) != DER26_POWER_PROTOCOL_VERSION)
    {
        consumer->version_error_count++;
        invalidate_transport(consumer);
        return false;
    }
    if(payload[7] != der26_power_crc8(can_id, payload))
    {
        consumer->crc_error_count++;
        invalidate_transport(consumer);
        return false;
    }
    if(!core_frame_semantic_valid(can_id, payload))
    {
        consumer->semantic_error_count++;
        invalidate_transport(consumer);
        return false;
    }

    const uint8_t counter = payload[0] & 0x0Fu;
    const uint8_t slot = frame_slot(can_id);
    const uint8_t slot_mask = (uint8_t)(1u << slot);
    /* The same message again, also just after its bundle completed: count it and
     * change nothing, so an old limit looks no fresher. The age bound keeps a
     * counter that has wrapped round from passing as a repeat. */
    const bool held = (consumer->stage_active != 0u) ?
        ((consumer->stage_mask & slot_mask) != 0u) :
        ((consumer->complete_seen != 0u) &&
         (consumer->last_complete_counter == counter));
    if(held && (counter == consumer->stage_counter) &&
       (memcmp(consumer->payload[slot], payload, 8u) == 0) &&
       ((uint32_t)(now_ms - consumer->stage_started_ms) <= DER26_POWER_MAX_AGE_MS))
    {
        consumer->duplicate_count++;
        return true;
    }
    if((consumer->stage_active == 0u) ||
       (counter != consumer->stage_counter))
    {
        if((consumer->stage_active != 0u) &&
           (consumer->stage_mask != DER26_POWER_FULL_MASK))
        {
            /* A frame was lost: count it, keep the last complete bundle. */
            consumer->counter_error_count++;
            consumer->good_bundle_streak = 0u;
        }
        consumer->stage_active = 1u;
        consumer->stage_counter = counter;
        consumer->stage_mask = 0u;
        consumer->stage_started_ms = now_ms;
    }
    if((uint32_t)(now_ms - consumer->stage_started_ms) >
       DER26_POWER_MAX_BUNDLE_SKEW_MS)
    {
        consumer->counter_error_count++;
        consumer->good_bundle_streak = 0u;
        consumer->stage_active = 0u;
        consumer->stage_mask = 0u;
        return false;
    }
    if((consumer->stage_mask & slot_mask) != 0u)
    {
        consumer->duplicate_count++;
        invalidate_transport(consumer);
        return false;
    }

    memcpy(consumer->payload[slot], payload, 8u);
    consumer->stage_mask |= slot_mask;
    if(consumer->stage_mask == DER26_POWER_FULL_MASK)
    {
        return complete_bundle(consumer, now_ms);
    }
    return true;
}

static bool active_bundle_fresh(const der26_power_consumer_t *consumer,
                                uint32_t now_ms)
{
    return (consumer != NULL) && (consumer->active_valid != 0u) &&
           ((uint32_t)(now_ms - consumer->active_immediate.received_ms) <=
            DER26_POWER_MAX_AGE_MS);
}

bool der26_power_consumer_get_immediate_authority(
    const der26_power_consumer_t *consumer,
    uint32_t now_ms,
    der26_power_immediate_authority_t *authority)
{
    if(authority == NULL)
    {
        return false;
    }
    memset(authority, 0, sizeof(*authority));
    if(!active_bundle_fresh(consumer, now_ms))
    {
        return false;
    }

    *authority = consumer->active_immediate;
    authority->valid = 1u;
    return true;
}

bool der26_power_consumer_get_feasibility_envelope(
    const der26_power_consumer_t *consumer,
    uint32_t now_ms,
    der26_power_feasibility_envelope_t *envelope)
{
    if(envelope == NULL)
    {
        return false;
    }
    memset(envelope, 0, sizeof(*envelope));
    if(!active_bundle_fresh(consumer, now_ms))
    {
        return false;
    }

    *envelope = consumer->active_envelope;
    if((consumer->binding_metadata.valid != 0u) &&
       (consumer->binding_metadata.counter == envelope->counter) &&
       ((uint32_t)(now_ms - consumer->binding_metadata.received_ms) <=
        DER26_POWER_MAX_AGE_MS) &&
       (tick_distance_ms(consumer->binding_metadata.received_ms,
                         consumer->active_immediate.received_ms) <=
        DER26_POWER_MAX_BUNDLE_SKEW_MS))
    {
        memcpy(envelope->discharge_binding,
               consumer->binding_metadata.discharge_binding,
               sizeof(envelope->discharge_binding));
        memcpy(envelope->charge_binding,
               consumer->binding_metadata.charge_binding,
               sizeof(envelope->charge_binding));
        memcpy(envelope->discharge_limiting_segment,
               consumer->binding_metadata.discharge_limiting_segment,
               sizeof(envelope->discharge_limiting_segment));
        memcpy(envelope->charge_limiting_segment,
               consumer->binding_metadata.charge_limiting_segment,
               sizeof(envelope->charge_limiting_segment));
        envelope->binding_metadata_received_ms =
            consumer->binding_metadata.received_ms;
        envelope->binding_metadata_valid = 1u;
    }
    return true;
}

bool der26_power_consumer_get_resource_state(
    const der26_power_consumer_t *consumer,
    uint32_t now_ms,
    der26_power_resource_state_t *resource)
{
    if(resource == NULL)
    {
        return false;
    }
    memset(resource, 0, sizeof(*resource));
    if(!active_bundle_fresh(consumer, now_ms) ||
       (consumer->resource.valid == 0u) ||
       (consumer->resource.counter != consumer->active_immediate.counter) ||
       ((uint32_t)(now_ms - consumer->resource.received_ms) >
        DER26_POWER_MAX_AGE_MS) ||
       (tick_distance_ms(consumer->resource.received_ms,
                         consumer->active_immediate.received_ms) >
        DER26_POWER_MAX_BUNDLE_SKEW_MS))
    {
        return false;
    }

    *resource = consumer->resource;
    resource->valid = 1u;
    return true;
}

bool der26_power_consumer_get_soh(const der26_power_consumer_t *consumer,
                                  uint32_t now_ms,
                                  der26_power_soh_t *soh)
{
    if(soh == NULL)
    {
        return false;
    }
    memset(soh, 0, sizeof(*soh));
    if(!active_bundle_fresh(consumer, now_ms))
    {
        return false;
    }

    *soh = consumer->active_soh;
    return true;
}
