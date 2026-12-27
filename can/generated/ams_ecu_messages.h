/* Written by Tools/can_messages.py from can/messages.toml. Do not change it here.
 * Author: Mahad Faisal* (2026)
 *
 * One struct for each message, with the raw numbers of the message. _pack writes the
 * eight bytes, unused bits are 0. _unpack reads them and checks nothing.
 * A message with only its id has bytes that are no fields: see can/MESSAGES.md. */
#ifndef AMS_ECU_MESSAGES_H
#define AMS_ECU_MESSAGES_H

#include <stdbool.h>
#include <stdint.h>

/* The same number: the other board knows the same messages */
#define CAN_MESSAGES_HASH 0xF0FD6774u

/* CRC-8 SAE J1850 over the id and bytes 0 to 6 */
static inline uint8_t can_checksum(uint16_t id, const uint8_t d[7])
{
    uint8_t crc = 0xFFu;
    for(int i = -2; i < 7; i++)
    {
        crc ^= (i == -2) ? (uint8_t)(id >> 8) : ((i == -1) ? (uint8_t)id : d[i]);
        for(int bit = 0; bit < 8; bit++) crc = (uint8_t)((crc << 1) ^ (((crc & 0x80u) != 0u) ? 0x1Du : 0u));
    }
    return (uint8_t)(crc ^ 0xFFu);
}

/* 0x680, from the AMS, every 100 ms: a repeated sequence does not count as new */
#define CAN_ID_STATUS 0x680u
typedef struct
{
    uint8_t version;                  /* 1 */
    uint8_t sequence;                 /* +1 for each group 0x680 to 0x68B */
    uint8_t state;                    /* app_state_t of the AMS */
    bool bms_ok;
    bool bms_inhibited;
    bool hard_fault;
    bool soft_fault;
    bool voltage_valid;
    bool current_valid;               /* for 0x681 and 0x68C */
    bool temp_valid;
    bool can_fault;
    bool voltage_fault;
    bool temp_fault;
    bool current_fault;
    bool charger_fault;
    bool adbms_diag_fault;
    bool task_heartbeat_fault;
    bool log_heartbeat_fault;
    uint8_t voltage_reason;           /* voltage_fault_reason_t */
    uint8_t temp_reason;              /* temperature_fault_reason_t */
    uint8_t current_reason;           /* current_fault_reason_t */
} can_status_t;

static inline void can_status_pack(const can_status_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->version;
    d[1] = (uint8_t)m->sequence;
    d[2] = (uint8_t)m->state;
    d[3] = (uint8_t)((m->bms_ok ? 0x01u : 0u) |
                     (m->bms_inhibited ? 0x02u : 0u) |
                     (m->hard_fault ? 0x04u : 0u) |
                     (m->soft_fault ? 0x08u : 0u) |
                     (m->voltage_valid ? 0x10u : 0u) |
                     (m->current_valid ? 0x20u : 0u) |
                     (m->temp_valid ? 0x40u : 0u) |
                     (m->can_fault ? 0x80u : 0u));
    d[4] = (uint8_t)((m->voltage_fault ? 0x01u : 0u) |
                     (m->temp_fault ? 0x02u : 0u) |
                     (m->current_fault ? 0x04u : 0u) |
                     (m->charger_fault ? 0x10u : 0u) |
                     (m->adbms_diag_fault ? 0x20u : 0u) |
                     (m->task_heartbeat_fault ? 0x40u : 0u) |
                     (m->log_heartbeat_fault ? 0x80u : 0u));
    d[5] = (uint8_t)m->voltage_reason;
    d[6] = (uint8_t)m->temp_reason;
    d[7] = (uint8_t)m->current_reason;
}

static inline void can_status_unpack(const uint8_t d[8], can_status_t *m)
{
    m->version = d[0];
    m->sequence = d[1];
    m->state = d[2];
    m->bms_ok = (d[3] & 0x01u) != 0u;
    m->bms_inhibited = (d[3] & 0x02u) != 0u;
    m->hard_fault = (d[3] & 0x04u) != 0u;
    m->soft_fault = (d[3] & 0x08u) != 0u;
    m->voltage_valid = (d[3] & 0x10u) != 0u;
    m->current_valid = (d[3] & 0x20u) != 0u;
    m->temp_valid = (d[3] & 0x40u) != 0u;
    m->can_fault = (d[3] & 0x80u) != 0u;
    m->voltage_fault = (d[4] & 0x01u) != 0u;
    m->temp_fault = (d[4] & 0x02u) != 0u;
    m->current_fault = (d[4] & 0x04u) != 0u;
    m->charger_fault = (d[4] & 0x10u) != 0u;
    m->adbms_diag_fault = (d[4] & 0x20u) != 0u;
    m->task_heartbeat_fault = (d[4] & 0x40u) != 0u;
    m->log_heartbeat_fault = (d[4] & 0x80u) != 0u;
    m->voltage_reason = d[5];
    m->temp_reason = d[6];
    m->current_reason = d[7];
}

/* 0x681, from the AMS, every 100 ms: the measured current limit of the ECU uses it for 400 ms at most */
#define CAN_ID_ELECTRICAL 0x681u
typedef struct
{
    uint16_t pack_voltage;            /* 0.1 V */
    int16_t pack_current;             /* 0.1 A, average of 100 ms, discharge is positive */
    uint16_t min_cell;                /* mV */
    uint16_t max_cell;                /* mV */
} can_electrical_t;

static inline void can_electrical_pack(const can_electrical_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->pack_voltage >> 8);
    d[1] = (uint8_t)m->pack_voltage;
    d[2] = (uint8_t)((uint16_t)m->pack_current >> 8);
    d[3] = (uint8_t)m->pack_current;
    d[4] = (uint8_t)((uint16_t)m->min_cell >> 8);
    d[5] = (uint8_t)m->min_cell;
    d[6] = (uint8_t)((uint16_t)m->max_cell >> 8);
    d[7] = (uint8_t)m->max_cell;
}

static inline void can_electrical_unpack(const uint8_t d[8], can_electrical_t *m)
{
    m->pack_voltage = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->pack_current = (int16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->min_cell = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->max_cell = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x682, from the AMS, every 100 ms: temperatures are -32768 when they are not valid */
#define CAN_ID_THERMAL 0x682u
typedef struct
{
    int16_t max_temp;                 /* 0.1 C */
    int16_t min_temp;                 /* 0.1 C */
    int16_t avg_temp;                 /* 0.1 C */
    uint8_t max_fan;                  /* % */
    bool temp_warning;
    bool fan_max;
    bool charge_stop;
    bool overtemp_pending;
    bool overtemp;
    bool severe_overtemp;
    bool fan_fault;
    bool temp_read_fault;             /* or the temperatures are not valid */
} can_thermal_t;

static inline void can_thermal_pack(const can_thermal_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->max_temp >> 8);
    d[1] = (uint8_t)m->max_temp;
    d[2] = (uint8_t)((uint16_t)m->min_temp >> 8);
    d[3] = (uint8_t)m->min_temp;
    d[4] = (uint8_t)((uint16_t)m->avg_temp >> 8);
    d[5] = (uint8_t)m->avg_temp;
    d[6] = (uint8_t)m->max_fan;
    d[7] = (uint8_t)((m->temp_warning ? 0x01u : 0u) |
                     (m->fan_max ? 0x02u : 0u) |
                     (m->charge_stop ? 0x04u : 0u) |
                     (m->overtemp_pending ? 0x08u : 0u) |
                     (m->overtemp ? 0x10u : 0u) |
                     (m->severe_overtemp ? 0x20u : 0u) |
                     (m->fan_fault ? 0x40u : 0u) |
                     (m->temp_read_fault ? 0x80u : 0u));
}

static inline void can_thermal_unpack(const uint8_t d[8], can_thermal_t *m)
{
    m->max_temp = (int16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->min_temp = (int16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->avg_temp = (int16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->max_fan = d[6];
    m->temp_warning = (d[7] & 0x01u) != 0u;
    m->fan_max = (d[7] & 0x02u) != 0u;
    m->charge_stop = (d[7] & 0x04u) != 0u;
    m->overtemp_pending = (d[7] & 0x08u) != 0u;
    m->overtemp = (d[7] & 0x10u) != 0u;
    m->severe_overtemp = (d[7] & 0x20u) != 0u;
    m->fan_fault = (d[7] & 0x40u) != 0u;
    m->temp_read_fault = (d[7] & 0x80u) != 0u;
}

/* 0x683, from the AMS, every 100 ms: where the highest and lowest cell and the hottest sensor are, counted from 0 */
#define CAN_ID_HEALTH 0x683u
typedef struct
{
    uint8_t max_cell_segment;
    uint8_t max_cell_index;
    uint8_t min_cell_segment;
    uint8_t min_cell_index;
    uint8_t max_temp_segment;
    uint8_t max_temp_index;
    uint8_t usable_cells;
    uint8_t usable_temps;
} can_health_t;

static inline void can_health_pack(const can_health_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->max_cell_segment;
    d[1] = (uint8_t)m->max_cell_index;
    d[2] = (uint8_t)m->min_cell_segment;
    d[3] = (uint8_t)m->min_cell_index;
    d[4] = (uint8_t)m->max_temp_segment;
    d[5] = (uint8_t)m->max_temp_index;
    d[6] = (uint8_t)m->usable_cells;
    d[7] = (uint8_t)m->usable_temps;
}

static inline void can_health_unpack(const uint8_t d[8], can_health_t *m)
{
    m->max_cell_segment = d[0];
    m->max_cell_index = d[1];
    m->min_cell_segment = d[2];
    m->min_cell_index = d[3];
    m->max_temp_segment = d[4];
    m->max_temp_index = d[5];
    m->usable_cells = d[6];
    m->usable_temps = d[7];
}

/* 0x684, from the AMS, every 100 ms: 0x684 to 0x687 count only together, with the same counter */
#define CAN_ID_DISCHARGE_LIMIT 0x684u
typedef struct
{
    uint8_t version;                  /* 2 */
    uint8_t counter;
    bool valid;
    bool authority_valid;
    bool capacity_prior;
    bool resistance_prior;
    bool ambient_proxy;
    bool slewed;
    bool direction_inhibit;
    bool fallback;
    uint16_t current;                 /* 0.1 A */
    uint16_t power;                   /* 10 W */
    uint8_t binding;                  /* ams_sop_binding_t: what limits */
    uint8_t segment;                  /* 15 = none */
} can_discharge_limit_t;

static inline void can_discharge_limit_pack(const can_discharge_limit_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->version & 0xFu) << 4) |
                     ((m->counter & 0xFu)));
    d[1] = (uint8_t)((m->valid ? 0x01u : 0u) |
                     (m->authority_valid ? 0x02u : 0u) |
                     (m->capacity_prior ? 0x04u : 0u) |
                     (m->resistance_prior ? 0x08u : 0u) |
                     (m->ambient_proxy ? 0x10u : 0u) |
                     (m->slewed ? 0x20u : 0u) |
                     (m->direction_inhibit ? 0x40u : 0u) |
                     (m->fallback ? 0x80u : 0u));
    d[2] = (uint8_t)((uint16_t)m->current >> 8);
    d[3] = (uint8_t)m->current;
    d[4] = (uint8_t)((uint16_t)m->power >> 8);
    d[5] = (uint8_t)m->power;
    d[6] = (uint8_t)(((m->binding & 0xFu) << 4) |
                     ((m->segment & 0xFu)));
    d[7] = can_checksum(CAN_ID_DISCHARGE_LIMIT, d);
}

static inline void can_discharge_limit_unpack(const uint8_t d[8], can_discharge_limit_t *m)
{
    m->version = (d[0] >> 4) & 0xFu;
    m->counter = (d[0]) & 0xFu;
    m->valid = (d[1] & 0x01u) != 0u;
    m->authority_valid = (d[1] & 0x02u) != 0u;
    m->capacity_prior = (d[1] & 0x04u) != 0u;
    m->resistance_prior = (d[1] & 0x08u) != 0u;
    m->ambient_proxy = (d[1] & 0x10u) != 0u;
    m->slewed = (d[1] & 0x20u) != 0u;
    m->direction_inhibit = (d[1] & 0x40u) != 0u;
    m->fallback = (d[1] & 0x80u) != 0u;
    m->current = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->power = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->binding = (d[6] >> 4) & 0xFu;
    m->segment = (d[6]) & 0xFu;
}

/* 0x685, from the AMS, every 100 ms */
#define CAN_ID_CHARGE_LIMIT 0x685u
typedef can_discharge_limit_t can_charge_limit_t;

static inline void can_charge_limit_pack(const can_charge_limit_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->version & 0xFu) << 4) |
                     ((m->counter & 0xFu)));
    d[1] = (uint8_t)((m->valid ? 0x01u : 0u) |
                     (m->authority_valid ? 0x02u : 0u) |
                     (m->capacity_prior ? 0x04u : 0u) |
                     (m->resistance_prior ? 0x08u : 0u) |
                     (m->ambient_proxy ? 0x10u : 0u) |
                     (m->slewed ? 0x20u : 0u) |
                     (m->direction_inhibit ? 0x40u : 0u) |
                     (m->fallback ? 0x80u : 0u));
    d[2] = (uint8_t)((uint16_t)m->current >> 8);
    d[3] = (uint8_t)m->current;
    d[4] = (uint8_t)((uint16_t)m->power >> 8);
    d[5] = (uint8_t)m->power;
    d[6] = (uint8_t)(((m->binding & 0xFu) << 4) |
                     ((m->segment & 0xFu)));
    d[7] = can_checksum(CAN_ID_CHARGE_LIMIT, d);
}

static inline void can_charge_limit_unpack(const uint8_t d[8], can_charge_limit_t *m)
{
    m->version = (d[0] >> 4) & 0xFu;
    m->counter = (d[0]) & 0xFu;
    m->valid = (d[1] & 0x01u) != 0u;
    m->authority_valid = (d[1] & 0x02u) != 0u;
    m->capacity_prior = (d[1] & 0x04u) != 0u;
    m->resistance_prior = (d[1] & 0x08u) != 0u;
    m->ambient_proxy = (d[1] & 0x10u) != 0u;
    m->slewed = (d[1] & 0x20u) != 0u;
    m->direction_inhibit = (d[1] & 0x40u) != 0u;
    m->fallback = (d[1] & 0x80u) != 0u;
    m->current = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->power = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->binding = (d[6] >> 4) & 0xFu;
    m->segment = (d[6]) & 0xFu;
}

/* 0x686, from the AMS, every 100 ms */
#define CAN_ID_HEALTH_ESTIMATE 0x686u
typedef struct
{
    uint8_t version;
    uint8_t counter;
    uint8_t capacity;                 /* % */
    uint8_t capacity_lower;           /* % */
    uint8_t resistance_growth;        /* 0.01, upper bound, 1 = new */
    uint8_t combined;                 /* % */
    bool capacity_valid;
    uint8_t capacity_confidence;      /* % */
    bool resistance_valid;
    uint8_t resistance_confidence;    /* % */
} can_health_estimate_t;

static inline void can_health_estimate_pack(const can_health_estimate_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->version & 0xFu) << 4) |
                     ((m->counter & 0xFu)));
    d[1] = (uint8_t)m->capacity;
    d[2] = (uint8_t)m->capacity_lower;
    d[3] = (uint8_t)m->resistance_growth;
    d[4] = (uint8_t)m->combined;
    d[5] = (uint8_t)((m->capacity_valid ? 0x80u : 0u) |
                     ((m->capacity_confidence & 0x7Fu)));
    d[6] = (uint8_t)((m->resistance_valid ? 0x80u : 0u) |
                     ((m->resistance_confidence & 0x7Fu)));
    d[7] = can_checksum(CAN_ID_HEALTH_ESTIMATE, d);
}

static inline void can_health_estimate_unpack(const uint8_t d[8], can_health_estimate_t *m)
{
    m->version = (d[0] >> 4) & 0xFu;
    m->counter = (d[0]) & 0xFu;
    m->capacity = d[1];
    m->capacity_lower = d[2];
    m->resistance_growth = d[3];
    m->combined = d[4];
    m->capacity_valid = (d[5] & 0x80u) != 0u;
    m->capacity_confidence = (d[5]) & 0x7Fu;
    m->resistance_valid = (d[6] & 0x80u) != 0u;
    m->resistance_confidence = (d[6]) & 0x7Fu;
}

/* 0x687, from the AMS, every 100 ms: constant current that is possible for 0.1, 10 and 30 s */
#define CAN_ID_ENVELOPE 0x687u
typedef struct
{
    uint8_t version;
    uint8_t counter;
    uint8_t discharge_100ms;          /* A */
    uint8_t discharge_10s;            /* A */
    uint8_t discharge_30s;            /* A */
    uint8_t charge_100ms;             /* A */
    uint8_t charge_10s;               /* A */
    uint8_t charge_30s;               /* A */
} can_envelope_t;

static inline void can_envelope_pack(const can_envelope_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->version & 0xFu) << 4) |
                     ((m->counter & 0xFu)));
    d[1] = (uint8_t)m->discharge_100ms;
    d[2] = (uint8_t)m->discharge_10s;
    d[3] = (uint8_t)m->discharge_30s;
    d[4] = (uint8_t)m->charge_100ms;
    d[5] = (uint8_t)m->charge_10s;
    d[6] = (uint8_t)m->charge_30s;
    d[7] = can_checksum(CAN_ID_ENVELOPE, d);
}

static inline void can_envelope_unpack(const uint8_t d[8], can_envelope_t *m)
{
    m->version = (d[0] >> 4) & 0xFu;
    m->counter = (d[0]) & 0xFu;
    m->discharge_100ms = d[1];
    m->discharge_10s = d[2];
    m->discharge_30s = d[3];
    m->charge_100ms = d[4];
    m->charge_10s = d[5];
    m->charge_30s = d[6];
}

/* 0x688, from the ECU: the AMS can read it, the ECU does not send it today */
#define CAN_ID_MISSION_REQUEST 0x688u
typedef struct
{
    uint8_t version;                  /* 1 */
    uint8_t counter;
    uint8_t profile;                  /* ams_mission_profile_t */
    bool stationary;
} can_mission_request_t;

static inline void can_mission_request_pack(const can_mission_request_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->version & 0xFu) << 4) |
                     ((m->counter & 0xFu)));
    d[1] = (uint8_t)m->profile;
    d[2] = (uint8_t)((m->stationary ? 0x01u : 0u));
    d[3] = 0u;
    d[4] = 0u;
    d[5] = 0u;
    d[6] = 0u;
    d[7] = can_checksum(CAN_ID_MISSION_REQUEST, d);
}

static inline void can_mission_request_unpack(const uint8_t d[8], can_mission_request_t *m)
{
    m->version = (d[0] >> 4) & 0xFu;
    m->counter = (d[0]) & 0xFu;
    m->profile = d[1];
    m->stationary = (d[2] & 0x01u) != 0u;
}

/* 0x689, from the AMS, every 100 ms: information only */
#define CAN_ID_STRATEGY 0x689u
typedef struct
{
    uint8_t version;
    uint8_t counter;
    uint8_t mission_profile;
    uint8_t mission_horizon;
    bool thermal_ready;
    bool fuse_authority_valid;
    bool limp;
    bool mission_fallback;
    uint8_t fuse_use;                 /* % */
    uint8_t min_core_temp;            /* C, offset -40 */
    uint16_t energy_to_target;        /* 0.1 Wh */
    uint8_t r0_progress;              /* % */
} can_strategy_t;

static inline void can_strategy_pack(const can_strategy_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->version & 0xFu) << 4) |
                     ((m->counter & 0xFu)));
    d[1] = (uint8_t)(((m->mission_profile & 0x3u)) |
                     ((m->mission_horizon & 0x3u) << 2) |
                     (m->thermal_ready ? 0x10u : 0u) |
                     (m->fuse_authority_valid ? 0x20u : 0u) |
                     (m->limp ? 0x40u : 0u) |
                     (m->mission_fallback ? 0x80u : 0u));
    d[2] = (uint8_t)m->fuse_use;
    d[3] = (uint8_t)m->min_core_temp;
    d[4] = (uint8_t)((uint16_t)m->energy_to_target >> 8);
    d[5] = (uint8_t)m->energy_to_target;
    d[6] = (uint8_t)m->r0_progress;
    d[7] = can_checksum(CAN_ID_STRATEGY, d);
}

static inline void can_strategy_unpack(const uint8_t d[8], can_strategy_t *m)
{
    m->version = (d[0] >> 4) & 0xFu;
    m->counter = (d[0]) & 0xFu;
    m->mission_profile = (d[1]) & 0x3u;
    m->mission_horizon = (d[1] >> 2) & 0x3u;
    m->thermal_ready = (d[1] & 0x10u) != 0u;
    m->fuse_authority_valid = (d[1] & 0x20u) != 0u;
    m->limp = (d[1] & 0x40u) != 0u;
    m->mission_fallback = (d[1] & 0x80u) != 0u;
    m->fuse_use = d[2];
    m->min_core_temp = d[3];
    m->energy_to_target = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->r0_progress = d[6];
}

/* 0x68A, from the AMS, every 100 ms: information only. What limits the current and in which segment, for 0.1, 10 and 30 s */
#define CAN_ID_BINDINGS 0x68Au
typedef struct
{
    uint8_t version;
    uint8_t counter;
    uint8_t discharge_100ms;
    uint8_t discharge_10s;
    uint8_t discharge_30s;
    uint8_t charge_100ms;
    uint8_t charge_10s;
    uint8_t charge_30s;
    uint8_t discharge_segment_100ms;
    uint8_t discharge_segment_10s;
    uint8_t discharge_segment_30s;
    uint8_t charge_segment_100ms;
    uint8_t charge_segment_10s;
    uint8_t charge_segment_30s;
} can_bindings_t;

static inline void can_bindings_pack(const can_bindings_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->version & 0xFu) << 4) |
                     ((m->counter & 0xFu)));
    d[1] = (uint8_t)(((m->discharge_100ms & 0xFu) << 4) |
                     ((m->discharge_10s & 0xFu)));
    d[2] = (uint8_t)(((m->discharge_30s & 0xFu) << 4) |
                     ((m->charge_100ms & 0xFu)));
    d[3] = (uint8_t)(((m->charge_10s & 0xFu) << 4) |
                     ((m->charge_30s & 0xFu)));
    d[4] = (uint8_t)(((m->discharge_segment_100ms & 0xFu) << 4) |
                     ((m->discharge_segment_10s & 0xFu)));
    d[5] = (uint8_t)(((m->discharge_segment_30s & 0xFu) << 4) |
                     ((m->charge_segment_100ms & 0xFu)));
    d[6] = (uint8_t)(((m->charge_segment_10s & 0xFu) << 4) |
                     ((m->charge_segment_30s & 0xFu)));
    d[7] = can_checksum(CAN_ID_BINDINGS, d);
}

static inline void can_bindings_unpack(const uint8_t d[8], can_bindings_t *m)
{
    m->version = (d[0] >> 4) & 0xFu;
    m->counter = (d[0]) & 0xFu;
    m->discharge_100ms = (d[1] >> 4) & 0xFu;
    m->discharge_10s = (d[1]) & 0xFu;
    m->discharge_30s = (d[2] >> 4) & 0xFu;
    m->charge_100ms = (d[2]) & 0xFu;
    m->charge_10s = (d[3] >> 4) & 0xFu;
    m->charge_30s = (d[3]) & 0xFu;
    m->discharge_segment_100ms = (d[4] >> 4) & 0xFu;
    m->discharge_segment_10s = (d[4]) & 0xFu;
    m->discharge_segment_30s = (d[5] >> 4) & 0xFu;
    m->charge_segment_100ms = (d[5]) & 0xFu;
    m->charge_segment_10s = (d[6] >> 4) & 0xFu;
    m->charge_segment_30s = (d[6]) & 0xFu;
}

/* 0x68B, from the AMS, every 100 ms: information only */
#define CAN_ID_CURRENT_SOURCE 0x68Bu
typedef struct
{
    uint8_t source;                   /* 0 none, 1 DHAB, 2 ADBMS2950 */
    uint8_t quality;                  /* 0 none, 1 not calibrated, 2 calibrated, 3 calibrated with a second sensor */
    uint8_t boundary;                 /* 1 = valid */
    uint8_t epoch;                    /* 1 */
    uint16_t sequence;                /* low half of the sample counter */
    uint16_t sample_age;              /* ms */
} can_current_source_t;

static inline void can_current_source_pack(const can_current_source_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->source;
    d[1] = (uint8_t)m->quality;
    d[2] = (uint8_t)m->boundary;
    d[3] = (uint8_t)m->epoch;
    d[4] = (uint8_t)((uint16_t)m->sequence >> 8);
    d[5] = (uint8_t)m->sequence;
    d[6] = (uint8_t)((uint16_t)m->sample_age >> 8);
    d[7] = (uint8_t)m->sample_age;
}

static inline void can_current_source_unpack(const uint8_t d[8], can_current_source_t *m)
{
    m->source = d[0];
    m->quality = d[1];
    m->boundary = d[2];
    m->epoch = d[3];
    m->sequence = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->sample_age = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x68C, from the AMS, every 20 ms: after every sample of the current sensor. Average and RMS only in builds with the sample stream, else 0 */
#define CAN_ID_FAST_CURRENT 0x68Cu
typedef struct
{
    int16_t current;                  /* 0.1 A, discharge is positive */
    bool valid;
    bool average_valid;
    uint8_t sequence;
    int16_t average;                  /* 0.1 A, of the last 20 ms */
    uint16_t rms;                     /* 0.1 A, of the last 20 ms */
} can_fast_current_t;

static inline void can_fast_current_pack(const can_fast_current_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->current >> 8);
    d[1] = (uint8_t)m->current;
    d[2] = (uint8_t)((m->valid ? 0x01u : 0u) |
                     (m->average_valid ? 0x02u : 0u));
    d[3] = (uint8_t)m->sequence;
    d[4] = (uint8_t)((uint16_t)m->average >> 8);
    d[5] = (uint8_t)m->average;
    d[6] = (uint8_t)((uint16_t)m->rms >> 8);
    d[7] = (uint8_t)m->rms;
}

static inline void can_fast_current_unpack(const uint8_t d[8], can_fast_current_t *m)
{
    m->current = (int16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->valid = (d[2] & 0x01u) != 0u;
    m->average_valid = (d[2] & 0x02u) != 0u;
    m->sequence = d[3];
    m->average = (int16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->rms = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x690, from the AMS, every 500 ms */
#define CAN_ID_LOG_HEARTBEAT 0x690u
typedef struct
{
    uint8_t version;                  /* 4 */
    uint8_t sequence;                 /* of the snapshot, as in 0x6AD */
    uint8_t state;                    /* app_state_t */
    bool bms_ok;
    bool air_state;
    bool imd_ok;
    bool hard_fault;
    bool soft_fault;
    bool charger_fault;
    bool can_fault;
    bool bms_inhibited;
    bool voltage_valid;
    bool current_valid;
    bool temp_valid;
    bool voltage_read_fault;
    bool temp_read_fault;
    bool sensor_fault;                /* current sensor */
    bool voltage_latched;
    bool temp_latched;
    bool current_fault;
    bool current_sensor_fault;        /* the same as sensor_fault */
    bool current_warning;
    bool current_pending;
    bool current_confirmed;
    bool current_latched;
    bool fuse_fault;
    bool estimator_fault;
    uint16_t uptime;                  /* s */
} can_log_heartbeat_t;

static inline void can_log_heartbeat_pack(const can_log_heartbeat_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->version;
    d[1] = (uint8_t)m->sequence;
    d[2] = (uint8_t)m->state;
    d[3] = (uint8_t)((m->bms_ok ? 0x01u : 0u) |
                     (m->air_state ? 0x02u : 0u) |
                     (m->imd_ok ? 0x04u : 0u) |
                     (m->hard_fault ? 0x08u : 0u) |
                     (m->soft_fault ? 0x10u : 0u) |
                     (m->charger_fault ? 0x20u : 0u) |
                     (m->can_fault ? 0x40u : 0u) |
                     (m->bms_inhibited ? 0x80u : 0u));
    d[4] = (uint8_t)((m->voltage_valid ? 0x01u : 0u) |
                     (m->current_valid ? 0x02u : 0u) |
                     (m->temp_valid ? 0x04u : 0u) |
                     (m->voltage_read_fault ? 0x08u : 0u) |
                     (m->temp_read_fault ? 0x10u : 0u) |
                     (m->sensor_fault ? 0x20u : 0u) |
                     (m->voltage_latched ? 0x40u : 0u) |
                     (m->temp_latched ? 0x80u : 0u));
    d[5] = (uint8_t)((m->current_fault ? 0x01u : 0u) |
                     (m->current_sensor_fault ? 0x02u : 0u) |
                     (m->current_warning ? 0x04u : 0u) |
                     (m->current_pending ? 0x08u : 0u) |
                     (m->current_confirmed ? 0x10u : 0u) |
                     (m->current_latched ? 0x20u : 0u) |
                     (m->fuse_fault ? 0x40u : 0u) |
                     (m->estimator_fault ? 0x80u : 0u));
    d[6] = (uint8_t)((uint16_t)m->uptime >> 8);
    d[7] = (uint8_t)m->uptime;
}

static inline void can_log_heartbeat_unpack(const uint8_t d[8], can_log_heartbeat_t *m)
{
    m->version = d[0];
    m->sequence = d[1];
    m->state = d[2];
    m->bms_ok = (d[3] & 0x01u) != 0u;
    m->air_state = (d[3] & 0x02u) != 0u;
    m->imd_ok = (d[3] & 0x04u) != 0u;
    m->hard_fault = (d[3] & 0x08u) != 0u;
    m->soft_fault = (d[3] & 0x10u) != 0u;
    m->charger_fault = (d[3] & 0x20u) != 0u;
    m->can_fault = (d[3] & 0x40u) != 0u;
    m->bms_inhibited = (d[3] & 0x80u) != 0u;
    m->voltage_valid = (d[4] & 0x01u) != 0u;
    m->current_valid = (d[4] & 0x02u) != 0u;
    m->temp_valid = (d[4] & 0x04u) != 0u;
    m->voltage_read_fault = (d[4] & 0x08u) != 0u;
    m->temp_read_fault = (d[4] & 0x10u) != 0u;
    m->sensor_fault = (d[4] & 0x20u) != 0u;
    m->voltage_latched = (d[4] & 0x40u) != 0u;
    m->temp_latched = (d[4] & 0x80u) != 0u;
    m->current_fault = (d[5] & 0x01u) != 0u;
    m->current_sensor_fault = (d[5] & 0x02u) != 0u;
    m->current_warning = (d[5] & 0x04u) != 0u;
    m->current_pending = (d[5] & 0x08u) != 0u;
    m->current_confirmed = (d[5] & 0x10u) != 0u;
    m->current_latched = (d[5] & 0x20u) != 0u;
    m->fuse_fault = (d[5] & 0x40u) != 0u;
    m->estimator_fault = (d[5] & 0x80u) != 0u;
    m->uptime = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x691, from the AMS, every 500 ms */
#define CAN_ID_LOG_FAULT_REASONS 0x691u
typedef struct
{
    uint8_t voltage;                  /* voltage_fault_reason_t */
    uint8_t voltage_latched;          /* voltage_fault_reason_t */
    uint8_t temp;                     /* temperature_fault_reason_t */
    uint8_t temp_pending;             /* temperature_fault_reason_t */
    uint8_t temp_latched;             /* temperature_fault_reason_t */
    uint8_t current;                  /* current_fault_reason_t */
    uint8_t current_latched;          /* current_fault_reason_t */
    uint8_t current_mode;             /* current_fault_mode_t */
} can_log_fault_reasons_t;

static inline void can_log_fault_reasons_pack(const can_log_fault_reasons_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->voltage;
    d[1] = (uint8_t)m->voltage_latched;
    d[2] = (uint8_t)m->temp;
    d[3] = (uint8_t)m->temp_pending;
    d[4] = (uint8_t)m->temp_latched;
    d[5] = (uint8_t)m->current;
    d[6] = (uint8_t)m->current_latched;
    d[7] = (uint8_t)m->current_mode;
}

static inline void can_log_fault_reasons_unpack(const uint8_t d[8], can_log_fault_reasons_t *m)
{
    m->voltage = d[0];
    m->voltage_latched = d[1];
    m->temp = d[2];
    m->temp_pending = d[3];
    m->temp_latched = d[4];
    m->current = d[5];
    m->current_latched = d[6];
    m->current_mode = d[7];
}

/* 0x692, from the AMS, every 500 ms */
#define CAN_ID_LOG_PACK 0x692u
typedef struct
{
    uint16_t pack_voltage;            /* 0.1 V */
    int16_t pack_current;             /* 0.1 A, discharge is positive */
    uint16_t min_cell;                /* mV */
    uint16_t max_cell;                /* mV */
} can_log_pack_t;

static inline void can_log_pack_pack(const can_log_pack_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->pack_voltage >> 8);
    d[1] = (uint8_t)m->pack_voltage;
    d[2] = (uint8_t)((uint16_t)m->pack_current >> 8);
    d[3] = (uint8_t)m->pack_current;
    d[4] = (uint8_t)((uint16_t)m->min_cell >> 8);
    d[5] = (uint8_t)m->min_cell;
    d[6] = (uint8_t)((uint16_t)m->max_cell >> 8);
    d[7] = (uint8_t)m->max_cell;
}

static inline void can_log_pack_unpack(const uint8_t d[8], can_log_pack_t *m)
{
    m->pack_voltage = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->pack_current = (int16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->min_cell = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->max_cell = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x693, from the AMS, every 500 ms */
#define CAN_ID_LOG_TEMP 0x693u
typedef struct
{
    int16_t max_temp;                 /* 0.1 C */
    int16_t min_temp;                 /* 0.1 C */
    int16_t avg_temp;                 /* 0.1 C */
    uint8_t max_fan;                  /* % */
    bool temp_warning;
    bool fan_max;
    bool charge_stop;
    bool overtemp_pending;
    bool overtemp;
    bool severe_overtemp;
} can_log_temp_t;

static inline void can_log_temp_pack(const can_log_temp_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->max_temp >> 8);
    d[1] = (uint8_t)m->max_temp;
    d[2] = (uint8_t)((uint16_t)m->min_temp >> 8);
    d[3] = (uint8_t)m->min_temp;
    d[4] = (uint8_t)((uint16_t)m->avg_temp >> 8);
    d[5] = (uint8_t)m->avg_temp;
    d[6] = (uint8_t)m->max_fan;
    d[7] = (uint8_t)((m->temp_warning ? 0x01u : 0u) |
                     (m->fan_max ? 0x02u : 0u) |
                     (m->charge_stop ? 0x04u : 0u) |
                     (m->overtemp_pending ? 0x08u : 0u) |
                     (m->overtemp ? 0x10u : 0u) |
                     (m->severe_overtemp ? 0x20u : 0u));
}

static inline void can_log_temp_unpack(const uint8_t d[8], can_log_temp_t *m)
{
    m->max_temp = (int16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->min_temp = (int16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->avg_temp = (int16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->max_fan = d[6];
    m->temp_warning = (d[7] & 0x01u) != 0u;
    m->fan_max = (d[7] & 0x02u) != 0u;
    m->charge_stop = (d[7] & 0x04u) != 0u;
    m->overtemp_pending = (d[7] & 0x08u) != 0u;
    m->overtemp = (d[7] & 0x10u) != 0u;
    m->severe_overtemp = (d[7] & 0x20u) != 0u;
}

/* 0x694, from the AMS, every 500 ms */
#define CAN_ID_LOG_VOLTAGE_HEALTH 0x694u
typedef struct
{
    uint8_t max_cell_segment;
    uint8_t max_cell_index;
    uint8_t min_cell_segment;
    uint8_t min_cell_index;
    uint8_t usable_cells;
    uint8_t updated_cells;
    uint8_t stale_cells;
    uint8_t bad_checksum;             /* cells */
} can_log_voltage_health_t;

static inline void can_log_voltage_health_pack(const can_log_voltage_health_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->max_cell_segment;
    d[1] = (uint8_t)m->max_cell_index;
    d[2] = (uint8_t)m->min_cell_segment;
    d[3] = (uint8_t)m->min_cell_index;
    d[4] = (uint8_t)m->usable_cells;
    d[5] = (uint8_t)m->updated_cells;
    d[6] = (uint8_t)m->stale_cells;
    d[7] = (uint8_t)m->bad_checksum;
}

static inline void can_log_voltage_health_unpack(const uint8_t d[8], can_log_voltage_health_t *m)
{
    m->max_cell_segment = d[0];
    m->max_cell_index = d[1];
    m->min_cell_segment = d[2];
    m->min_cell_index = d[3];
    m->usable_cells = d[4];
    m->updated_cells = d[5];
    m->stale_cells = d[6];
    m->bad_checksum = d[7];
}

/* 0x695, from the AMS, every 500 ms */
#define CAN_ID_LOG_TEMP_HEALTH 0x695u
typedef struct
{
    uint8_t max_temp_segment;
    uint8_t max_temp_index;
    uint8_t min_temp_segment;
    uint8_t min_temp_index;
    uint8_t usable_temps;
    uint8_t updated_temps;
    uint8_t stale_temps;
    uint8_t invalid_temps;
} can_log_temp_health_t;

static inline void can_log_temp_health_pack(const can_log_temp_health_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->max_temp_segment;
    d[1] = (uint8_t)m->max_temp_index;
    d[2] = (uint8_t)m->min_temp_segment;
    d[3] = (uint8_t)m->min_temp_index;
    d[4] = (uint8_t)m->usable_temps;
    d[5] = (uint8_t)m->updated_temps;
    d[6] = (uint8_t)m->stale_temps;
    d[7] = (uint8_t)m->invalid_temps;
}

static inline void can_log_temp_health_unpack(const uint8_t d[8], can_log_temp_health_t *m)
{
    m->max_temp_segment = d[0];
    m->max_temp_index = d[1];
    m->min_temp_segment = d[2];
    m->min_temp_index = d[3];
    m->usable_temps = d[4];
    m->updated_temps = d[5];
    m->stale_temps = d[6];
    m->invalid_temps = d[7];
}

/* 0x696, from the AMS, every 500 ms */
#define CAN_ID_LOG_CHARGER 0x696u
typedef struct
{
    uint16_t target_voltage;          /* 0.1 V */
    uint16_t target_current;          /* 0.1 A */
    uint16_t voltage;                 /* 0.1 V */
    bool hardware_fail;
    bool overtemp_fail;
    bool input_voltage_fail;
    bool voltage_sense_fail;
    bool communication_fail;
    bool temp_stop;
    bool voltage_stop;
    bool charge_disabled;
    uint8_t charger_flags;            /* status byte of the charger */
} can_log_charger_t;

static inline void can_log_charger_pack(const can_log_charger_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->target_voltage >> 8);
    d[1] = (uint8_t)m->target_voltage;
    d[2] = (uint8_t)((uint16_t)m->target_current >> 8);
    d[3] = (uint8_t)m->target_current;
    d[4] = (uint8_t)((uint16_t)m->voltage >> 8);
    d[5] = (uint8_t)m->voltage;
    d[6] = (uint8_t)((m->hardware_fail ? 0x01u : 0u) |
                     (m->overtemp_fail ? 0x02u : 0u) |
                     (m->input_voltage_fail ? 0x04u : 0u) |
                     (m->voltage_sense_fail ? 0x08u : 0u) |
                     (m->communication_fail ? 0x10u : 0u) |
                     (m->temp_stop ? 0x20u : 0u) |
                     (m->voltage_stop ? 0x40u : 0u) |
                     (m->charge_disabled ? 0x80u : 0u));
    d[7] = (uint8_t)m->charger_flags;
}

static inline void can_log_charger_unpack(const uint8_t d[8], can_log_charger_t *m)
{
    m->target_voltage = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->target_current = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->voltage = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->hardware_fail = (d[6] & 0x01u) != 0u;
    m->overtemp_fail = (d[6] & 0x02u) != 0u;
    m->input_voltage_fail = (d[6] & 0x04u) != 0u;
    m->voltage_sense_fail = (d[6] & 0x08u) != 0u;
    m->communication_fail = (d[6] & 0x10u) != 0u;
    m->temp_stop = (d[6] & 0x20u) != 0u;
    m->voltage_stop = (d[6] & 0x40u) != 0u;
    m->charge_disabled = (d[6] & 0x80u) != 0u;
    m->charger_flags = d[7];
}

/* 0x697, from the AMS, every 500 ms */
#define CAN_ID_LOG_CURRENT 0x697u
typedef struct
{
    int16_t pack_current;             /* 0.1 A */
    uint8_t range;                    /* current_sensor_range_t */
    uint8_t reading;                  /* current_sensor_reason_t */
    uint8_t fault;                    /* current_fault_reason_t */
    uint8_t fault_latched;            /* current_fault_reason_t */
    uint16_t pending;                 /* ms */
} can_log_current_t;

static inline void can_log_current_pack(const can_log_current_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->pack_current >> 8);
    d[1] = (uint8_t)m->pack_current;
    d[2] = (uint8_t)m->range;
    d[3] = (uint8_t)m->reading;
    d[4] = (uint8_t)m->fault;
    d[5] = (uint8_t)m->fault_latched;
    d[6] = (uint8_t)((uint16_t)m->pending >> 8);
    d[7] = (uint8_t)m->pending;
}

static inline void can_log_current_unpack(const uint8_t d[8], can_log_current_t *m)
{
    m->pack_current = (int16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->range = d[2];
    m->reading = d[3];
    m->fault = d[4];
    m->fault_latched = d[5];
    m->pending = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x698, from the AMS, every 500 ms */
#define CAN_ID_LOG_CELL_CHIPS 0x698u
typedef struct
{
    uint8_t status;                   /* HAL_StatusTypeDef */
    uint8_t transfer;                 /* HAL_StatusTypeDef */
    uint8_t last_op;
    uint8_t errors;
    uint16_t bad_checksum;            /* one bit for each chip */
    uint16_t wrong_counter;           /* one bit for each chip */
} can_log_cell_chips_t;

static inline void can_log_cell_chips_pack(const can_log_cell_chips_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->status;
    d[1] = (uint8_t)m->transfer;
    d[2] = (uint8_t)m->last_op;
    d[3] = (uint8_t)m->errors;
    d[4] = (uint8_t)((uint16_t)m->bad_checksum >> 8);
    d[5] = (uint8_t)m->bad_checksum;
    d[6] = (uint8_t)((uint16_t)m->wrong_counter >> 8);
    d[7] = (uint8_t)m->wrong_counter;
}

static inline void can_log_cell_chips_unpack(const uint8_t d[8], can_log_cell_chips_t *m)
{
    m->status = d[0];
    m->transfer = d[1];
    m->last_op = d[2];
    m->errors = d[3];
    m->bad_checksum = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->wrong_counter = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x699, from the AMS, every 500 ms */
#define CAN_ID_LOG_CELL_CHIP_COUNTS 0x699u
typedef struct
{
    uint16_t errors;
    uint16_t counter_errors;
    uint16_t good_checksum;           /* one bit for each chip */
    uint16_t last_command;
} can_log_cell_chip_counts_t;

static inline void can_log_cell_chip_counts_pack(const can_log_cell_chip_counts_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->errors >> 8);
    d[1] = (uint8_t)m->errors;
    d[2] = (uint8_t)((uint16_t)m->counter_errors >> 8);
    d[3] = (uint8_t)m->counter_errors;
    d[4] = (uint8_t)((uint16_t)m->good_checksum >> 8);
    d[5] = (uint8_t)m->good_checksum;
    d[6] = (uint8_t)((uint16_t)m->last_command >> 8);
    d[7] = (uint8_t)m->last_command;
}

static inline void can_log_cell_chip_counts_unpack(const uint8_t d[8], can_log_cell_chip_counts_t *m)
{
    m->errors = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->counter_errors = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->good_checksum = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->last_command = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x69A, from the AMS, every 500 ms: ADBMS2950 */
#define CAN_ID_LOG_PACK_MONITOR 0x69Au
typedef struct
{
    uint8_t status;                   /* HAL_StatusTypeDef */
    uint8_t transfer;                 /* HAL_StatusTypeDef */
    uint8_t last_op;
    uint8_t errors;
    uint16_t bad_checksum;            /* one bit for each chip */
    bool enabled;
    uint8_t chips;
} can_log_pack_monitor_t;

static inline void can_log_pack_monitor_pack(const can_log_pack_monitor_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->status;
    d[1] = (uint8_t)m->transfer;
    d[2] = (uint8_t)m->last_op;
    d[3] = (uint8_t)m->errors;
    d[4] = (uint8_t)((uint16_t)m->bad_checksum >> 8);
    d[5] = (uint8_t)m->bad_checksum;
    d[6] = (uint8_t)((m->enabled ? 0x01u : 0u));
    d[7] = (uint8_t)m->chips;
}

static inline void can_log_pack_monitor_unpack(const uint8_t d[8], can_log_pack_monitor_t *m)
{
    m->status = d[0];
    m->transfer = d[1];
    m->last_op = d[2];
    m->errors = d[3];
    m->bad_checksum = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->enabled = (d[6] & 0x01u) != 0u;
    m->chips = d[7];
}

/* 0x69B, from the AMS, every 500 ms: one bit for each AMS_HEARTBEAT_* */
#define CAN_ID_LOG_TASKS 0x69Bu
typedef struct
{
    uint16_t stopped;
    uint16_t seen;
    uint16_t stopped_safety;          /* only those that count for BMS_OK */
    bool task_fault;
    bool log_task_fault;
    uint8_t log_task_heartbeat;
} can_log_tasks_t;

static inline void can_log_tasks_pack(const can_log_tasks_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->stopped >> 8);
    d[1] = (uint8_t)m->stopped;
    d[2] = (uint8_t)((uint16_t)m->seen >> 8);
    d[3] = (uint8_t)m->seen;
    d[4] = (uint8_t)((uint16_t)m->stopped_safety >> 8);
    d[5] = (uint8_t)m->stopped_safety;
    d[6] = (uint8_t)((m->task_fault ? 0x01u : 0u) |
                     (m->log_task_fault ? 0x02u : 0u));
    d[7] = (uint8_t)m->log_task_heartbeat;
}

static inline void can_log_tasks_unpack(const uint8_t d[8], can_log_tasks_t *m)
{
    m->stopped = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->seen = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->stopped_safety = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->task_fault = (d[6] & 0x01u) != 0u;
    m->log_task_fault = (d[6] & 0x02u) != 0u;
    m->log_task_heartbeat = d[7];
}

/* 0x69C, from the AMS, every 500 ms */
#define CAN_ID_LOG_CAN 0x69Cu
typedef struct
{
    uint32_t error_code;              /* HAL_CAN_ERROR_* bits */
    uint8_t bus_offs;
    uint8_t errors;
    uint8_t recoveries;
    bool bus_off_fault;
    bool recovering;
} can_log_can_t;

static inline void can_log_can_pack(const can_log_can_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint32_t)m->error_code >> 24);
    d[1] = (uint8_t)((uint32_t)m->error_code >> 16);
    d[2] = (uint8_t)((uint32_t)m->error_code >> 8);
    d[3] = (uint8_t)m->error_code;
    d[4] = (uint8_t)m->bus_offs;
    d[5] = (uint8_t)m->errors;
    d[6] = (uint8_t)m->recoveries;
    d[7] = (uint8_t)((m->bus_off_fault ? 0x01u : 0u) |
                     (m->recovering ? 0x02u : 0u));
}

static inline void can_log_can_unpack(const uint8_t d[8], can_log_can_t *m)
{
    m->error_code = ((uint32_t)d[0] << 24) | ((uint32_t)d[1] << 16) | ((uint32_t)d[2] << 8) | d[3];
    m->bus_offs = d[4];
    m->errors = d[5];
    m->recoveries = d[6];
    m->bus_off_fault = (d[7] & 0x01u) != 0u;
    m->recovering = (d[7] & 0x02u) != 0u;
}

/* 0x69D, from the AMS, every 500 ms */
#define CAN_ID_LOG_SAFETY 0x69Du
typedef struct
{
    uint32_t reset_flags;             /* RCC_CSR */
    uint8_t last_panic;               /* ams_panic_reason_t */
    uint8_t panics;
    uint8_t blocked_bms_ok;           /* how often BMS_OK was kept off */
    bool panic_active;
    bool bms_inhibited;
    bool balance_inhibited;
    bool bms_ok;
    bool hard_fault;
    bool task_fault;
    bool log_task_fault;
} can_log_safety_t;

static inline void can_log_safety_pack(const can_log_safety_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint32_t)m->reset_flags >> 24);
    d[1] = (uint8_t)((uint32_t)m->reset_flags >> 16);
    d[2] = (uint8_t)((uint32_t)m->reset_flags >> 8);
    d[3] = (uint8_t)m->reset_flags;
    d[4] = (uint8_t)m->last_panic;
    d[5] = (uint8_t)m->panics;
    d[6] = (uint8_t)m->blocked_bms_ok;
    d[7] = (uint8_t)((m->panic_active ? 0x01u : 0u) |
                     (m->bms_inhibited ? 0x02u : 0u) |
                     (m->balance_inhibited ? 0x04u : 0u) |
                     (m->bms_ok ? 0x08u : 0u) |
                     (m->hard_fault ? 0x10u : 0u) |
                     (m->task_fault ? 0x20u : 0u) |
                     (m->log_task_fault ? 0x40u : 0u));
}

static inline void can_log_safety_unpack(const uint8_t d[8], can_log_safety_t *m)
{
    m->reset_flags = ((uint32_t)d[0] << 24) | ((uint32_t)d[1] << 16) | ((uint32_t)d[2] << 8) | d[3];
    m->last_panic = d[4];
    m->panics = d[5];
    m->blocked_bms_ok = d[6];
    m->panic_active = (d[7] & 0x01u) != 0u;
    m->bms_inhibited = (d[7] & 0x02u) != 0u;
    m->balance_inhibited = (d[7] & 0x04u) != 0u;
    m->bms_ok = (d[7] & 0x08u) != 0u;
    m->hard_fault = (d[7] & 0x10u) != 0u;
    m->task_fault = (d[7] & 0x20u) != 0u;
    m->log_task_fault = (d[7] & 0x40u) != 0u;
}

/* 0x69E, from the AMS, every 500 ms */
#define CAN_ID_LOG_WATCHDOG 0x69Eu
typedef struct
{
    bool enabled;
    bool started;
    bool feeding;
    uint8_t last_block;               /* ams_watchdog_block_reason_t */
    uint16_t feeds;
    uint16_t blocks;
    uint16_t since_last_feed;         /* 0.1 s */
} can_log_watchdog_t;

static inline void can_log_watchdog_pack(const can_log_watchdog_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((m->enabled ? 0x01u : 0u) |
                     (m->started ? 0x02u : 0u) |
                     (m->feeding ? 0x04u : 0u));
    d[1] = (uint8_t)m->last_block;
    d[2] = (uint8_t)((uint16_t)m->feeds >> 8);
    d[3] = (uint8_t)m->feeds;
    d[4] = (uint8_t)((uint16_t)m->blocks >> 8);
    d[5] = (uint8_t)m->blocks;
    d[6] = (uint8_t)((uint16_t)m->since_last_feed >> 8);
    d[7] = (uint8_t)m->since_last_feed;
}

static inline void can_log_watchdog_unpack(const uint8_t d[8], can_log_watchdog_t *m)
{
    m->enabled = (d[0] & 0x01u) != 0u;
    m->started = (d[0] & 0x02u) != 0u;
    m->feeding = (d[0] & 0x04u) != 0u;
    m->last_block = d[1];
    m->feeds = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->blocks = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->since_last_feed = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x69F, from the AMS, every 500 ms */
#define CAN_ID_LOG_CELL_CHIP_CHECKS 0x69Fu
typedef struct
{
    uint16_t scans;
    uint8_t status_checks;
    uint8_t config_checks;
    uint8_t open_wire_checks;
    uint8_t last_status;              /* HAL_StatusTypeDef */
    bool fault;
    bool config_fault;
    bool status_fault;
    bool open_wire_fault;
    bool scan_active;
    bool hil_build;
    bool balance_write_fault;
    bool voltage_degraded;
    bool hil_measured;
    bool hil_truth;
    bool hil_summary;
    bool temp_unavailable;
    bool chips_ready;
    bool last_scan_ok;
    bool only_c_readings;             /* the same as voltage_degraded */
    bool s_reading_fault;
} can_log_cell_chip_checks_t;

static inline void can_log_cell_chip_checks_pack(const can_log_cell_chip_checks_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->scans >> 8);
    d[1] = (uint8_t)m->scans;
    d[2] = (uint8_t)m->status_checks;
    d[3] = (uint8_t)m->config_checks;
    d[4] = (uint8_t)m->open_wire_checks;
    d[5] = (uint8_t)m->last_status;
    d[6] = (uint8_t)((m->fault ? 0x01u : 0u) |
                     (m->config_fault ? 0x02u : 0u) |
                     (m->status_fault ? 0x04u : 0u) |
                     (m->open_wire_fault ? 0x08u : 0u) |
                     (m->scan_active ? 0x10u : 0u) |
                     (m->hil_build ? 0x20u : 0u) |
                     (m->balance_write_fault ? 0x40u : 0u) |
                     (m->voltage_degraded ? 0x80u : 0u));
    d[7] = (uint8_t)((m->hil_measured ? 0x01u : 0u) |
                     (m->hil_truth ? 0x02u : 0u) |
                     (m->hil_summary ? 0x04u : 0u) |
                     (m->temp_unavailable ? 0x08u : 0u) |
                     (m->chips_ready ? 0x10u : 0u) |
                     (m->last_scan_ok ? 0x20u : 0u) |
                     (m->only_c_readings ? 0x40u : 0u) |
                     (m->s_reading_fault ? 0x80u : 0u));
}

static inline void can_log_cell_chip_checks_unpack(const uint8_t d[8], can_log_cell_chip_checks_t *m)
{
    m->scans = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->status_checks = d[2];
    m->config_checks = d[3];
    m->open_wire_checks = d[4];
    m->last_status = d[5];
    m->fault = (d[6] & 0x01u) != 0u;
    m->config_fault = (d[6] & 0x02u) != 0u;
    m->status_fault = (d[6] & 0x04u) != 0u;
    m->open_wire_fault = (d[6] & 0x08u) != 0u;
    m->scan_active = (d[6] & 0x10u) != 0u;
    m->hil_build = (d[6] & 0x20u) != 0u;
    m->balance_write_fault = (d[6] & 0x40u) != 0u;
    m->voltage_degraded = (d[6] & 0x80u) != 0u;
    m->hil_measured = (d[7] & 0x01u) != 0u;
    m->hil_truth = (d[7] & 0x02u) != 0u;
    m->hil_summary = (d[7] & 0x04u) != 0u;
    m->temp_unavailable = (d[7] & 0x08u) != 0u;
    m->chips_ready = (d[7] & 0x10u) != 0u;
    m->last_scan_ok = (d[7] & 0x20u) != 0u;
    m->only_c_readings = (d[7] & 0x40u) != 0u;
    m->s_reading_fault = (d[7] & 0x80u) != 0u;
}

/* 0x6A0, from the AMS, every 500 ms: three cells, each group once every 500 ms, 0xFFFF or 0 when not valid */
#define CAN_ID_LOG_CELLS 0x6A0u
typedef struct
{
    uint8_t segment;                  /* from 0 */
    uint8_t sequence;                 /* low bits of the snapshot sequence in 0x6AD */
    uint8_t first_cell;               /* from 0 */
    uint16_t cell_0;                  /* mV */
    uint16_t cell_1;                  /* mV */
    uint16_t cell_2;                  /* mV */
} can_log_cells_t;

static inline void can_log_cells_pack(const can_log_cells_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->segment & 0x7u)) |
                     ((m->sequence & 0x1Fu) << 3));
    d[1] = (uint8_t)m->first_cell;
    d[2] = (uint8_t)((uint16_t)m->cell_0 >> 8);
    d[3] = (uint8_t)m->cell_0;
    d[4] = (uint8_t)((uint16_t)m->cell_1 >> 8);
    d[5] = (uint8_t)m->cell_1;
    d[6] = (uint8_t)((uint16_t)m->cell_2 >> 8);
    d[7] = (uint8_t)m->cell_2;
}

static inline void can_log_cells_unpack(const uint8_t d[8], can_log_cells_t *m)
{
    m->segment = (d[0]) & 0x7u;
    m->sequence = (d[0] >> 3) & 0x1Fu;
    m->first_cell = d[1];
    m->cell_0 = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->cell_1 = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->cell_2 = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x6A1, from the AMS, every 500 ms: three thermistors, each group once every 500 ms, -32768 when not valid */
#define CAN_ID_LOG_TEMPS 0x6A1u
typedef struct
{
    uint8_t segment;                  /* from 0 */
    uint8_t sequence;                 /* as in 0x6A0 */
    uint8_t first_sensor;             /* from 0 */
    int16_t temp_0;                   /* 0.1 C */
    int16_t temp_1;                   /* 0.1 C */
    int16_t temp_2;                   /* 0.1 C */
} can_log_temps_t;

static inline void can_log_temps_pack(const can_log_temps_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->segment & 0x7u)) |
                     ((m->sequence & 0x1Fu) << 3));
    d[1] = (uint8_t)m->first_sensor;
    d[2] = (uint8_t)((uint16_t)m->temp_0 >> 8);
    d[3] = (uint8_t)m->temp_0;
    d[4] = (uint8_t)((uint16_t)m->temp_1 >> 8);
    d[5] = (uint8_t)m->temp_1;
    d[6] = (uint8_t)((uint16_t)m->temp_2 >> 8);
    d[7] = (uint8_t)m->temp_2;
}

static inline void can_log_temps_unpack(const uint8_t d[8], can_log_temps_t *m)
{
    m->segment = (d[0]) & 0x7u;
    m->sequence = (d[0] >> 3) & 0x1Fu;
    m->first_sensor = d[1];
    m->temp_0 = (int16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->temp_1 = (int16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->temp_2 = (int16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x6A2, from the AMS, every 500 ms: one bit for each cell of a segment */
#define CAN_ID_LOG_CELL_MASKS 0x6A2u
typedef struct
{
    uint8_t segment;                  /* from 0 */
    uint8_t sequence;                 /* as in 0x6A0 */
    uint16_t updated;
    uint16_t usable;
    uint16_t stale;
} can_log_cell_masks_t;

static inline void can_log_cell_masks_pack(const can_log_cell_masks_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->segment & 0x7u)) |
                     ((m->sequence & 0x1Fu) << 3));
    d[1] = (uint8_t)((uint16_t)m->updated >> 8);
    d[2] = (uint8_t)m->updated;
    d[3] = (uint8_t)((uint16_t)m->usable >> 8);
    d[4] = (uint8_t)m->usable;
    d[5] = (uint8_t)((uint16_t)m->stale >> 8);
    d[6] = (uint8_t)m->stale;
    d[7] = 0u;
}

static inline void can_log_cell_masks_unpack(const uint8_t d[8], can_log_cell_masks_t *m)
{
    m->segment = (d[0]) & 0x7u;
    m->sequence = (d[0] >> 3) & 0x1Fu;
    m->updated = (uint16_t)(((uint16_t)d[1] << 8) | d[2]);
    m->usable = (uint16_t)(((uint16_t)d[3] << 8) | d[4]);
    m->stale = (uint16_t)(((uint16_t)d[5] << 8) | d[6]);
}

/* 0x6A3, from the AMS, every 500 ms: one bit for each thermistor of a segment */
#define CAN_ID_LOG_TEMP_MASKS 0x6A3u
typedef struct
{
    uint8_t segment;                  /* from 0 */
    uint8_t sequence;                 /* as in 0x6A0 */
    uint32_t updated;
    uint32_t usable;
} can_log_temp_masks_t;

static inline void can_log_temp_masks_pack(const can_log_temp_masks_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->segment & 0x7u)) |
                     ((m->sequence & 0x1Fu) << 3));
    d[1] = (uint8_t)(m->updated >> 16);
    d[2] = (uint8_t)(m->updated >> 8);
    d[3] = (uint8_t)(m->updated >> 0);
    d[4] = (uint8_t)(m->usable >> 16);
    d[5] = (uint8_t)(m->usable >> 8);
    d[6] = (uint8_t)(m->usable >> 0);
    d[7] = 0u;
}

static inline void can_log_temp_masks_unpack(const uint8_t d[8], can_log_temp_masks_t *m)
{
    m->segment = (d[0]) & 0x7u;
    m->sequence = (d[0] >> 3) & 0x1Fu;
    m->updated = ((uint32_t)d[1] << 16) | ((uint32_t)d[2] << 8) | d[3];
    m->usable = ((uint32_t)d[4] << 16) | ((uint32_t)d[5] << 8) | d[6];
}

/* 0x6A4, from the AMS, every 500 ms: one bit for each thermistor of a segment */
#define CAN_ID_LOG_TEMP_BAD_MASKS 0x6A4u
typedef struct
{
    uint8_t segment;                  /* from 0 */
    uint8_t sequence;                 /* as in 0x6A0 */
    uint32_t stale;
    uint32_t invalid;
} can_log_temp_bad_masks_t;

static inline void can_log_temp_bad_masks_pack(const can_log_temp_bad_masks_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->segment & 0x7u)) |
                     ((m->sequence & 0x1Fu) << 3));
    d[1] = (uint8_t)(m->stale >> 16);
    d[2] = (uint8_t)(m->stale >> 8);
    d[3] = (uint8_t)(m->stale >> 0);
    d[4] = (uint8_t)(m->invalid >> 16);
    d[5] = (uint8_t)(m->invalid >> 8);
    d[6] = (uint8_t)(m->invalid >> 0);
    d[7] = 0u;
}

static inline void can_log_temp_bad_masks_unpack(const uint8_t d[8], can_log_temp_bad_masks_t *m)
{
    m->segment = (d[0]) & 0x7u;
    m->sequence = (d[0] >> 3) & 0x1Fu;
    m->stale = ((uint32_t)d[1] << 16) | ((uint32_t)d[2] << 8) | d[3];
    m->invalid = ((uint32_t)d[4] << 16) | ((uint32_t)d[5] << 8) | d[6];
}

/* 0x6A5, from the AMS, every 500 ms */
#define CAN_ID_LOG_CELL_CHECKSUMS 0x6A5u
typedef struct
{
    uint8_t segment;                  /* from 0 */
    uint8_t sequence;                 /* as in 0x6A0 */
    uint16_t bad_checksum;            /* one bit for each cell */
    uint8_t bad_cells;
} can_log_cell_checksums_t;

static inline void can_log_cell_checksums_pack(const can_log_cell_checksums_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->segment & 0x7u)) |
                     ((m->sequence & 0x1Fu) << 3));
    d[1] = (uint8_t)((uint16_t)m->bad_checksum >> 8);
    d[2] = (uint8_t)m->bad_checksum;
    d[3] = (uint8_t)m->bad_cells;
    d[4] = 0u;
    d[5] = 0u;
    d[6] = 0u;
    d[7] = 0u;
}

static inline void can_log_cell_checksums_unpack(const uint8_t d[8], can_log_cell_checksums_t *m)
{
    m->segment = (d[0]) & 0x7u;
    m->sequence = (d[0] >> 3) & 0x1Fu;
    m->bad_checksum = (uint16_t)(((uint16_t)d[1] << 8) | d[2]);
    m->bad_cells = d[3];
}

/* 0x6A6, from the AMS, every 500 ms */
#define CAN_ID_LOG_CURRENT_ADC 0x6A6u
typedef struct
{
    uint16_t count_800a;              /* converter counts */
    uint16_t count_50a;               /* converter counts */
    uint8_t range;                    /* current_sensor_range_t */
    uint8_t reading;                  /* current_sensor_reason_t */
    bool fresh_800a;
    bool fresh_50a;
    bool last_read_ok;
    bool current_valid;
    bool sensor_fault;
    bool zero_calibrated;
    uint8_t zero_count;
} can_log_current_adc_t;

static inline void can_log_current_adc_pack(const can_log_current_adc_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->count_800a >> 8);
    d[1] = (uint8_t)m->count_800a;
    d[2] = (uint8_t)((uint16_t)m->count_50a >> 8);
    d[3] = (uint8_t)m->count_50a;
    d[4] = (uint8_t)m->range;
    d[5] = (uint8_t)m->reading;
    d[6] = (uint8_t)((m->fresh_800a ? 0x01u : 0u) |
                     (m->fresh_50a ? 0x02u : 0u) |
                     (m->last_read_ok ? 0x04u : 0u) |
                     (m->current_valid ? 0x08u : 0u) |
                     (m->sensor_fault ? 0x10u : 0u) |
                     (m->zero_calibrated ? 0x20u : 0u));
    d[7] = (uint8_t)m->zero_count;
}

static inline void can_log_current_adc_unpack(const uint8_t d[8], can_log_current_adc_t *m)
{
    m->count_800a = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->count_50a = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->range = d[4];
    m->reading = d[5];
    m->fresh_800a = (d[6] & 0x01u) != 0u;
    m->fresh_50a = (d[6] & 0x02u) != 0u;
    m->last_read_ok = (d[6] & 0x04u) != 0u;
    m->current_valid = (d[6] & 0x08u) != 0u;
    m->sensor_fault = (d[6] & 0x10u) != 0u;
    m->zero_calibrated = (d[6] & 0x20u) != 0u;
    m->zero_count = d[7];
}

/* 0x6A7, from the AMS, every 500 ms */
#define CAN_ID_LOG_CHARGER_DETAIL 0x6A7u
typedef struct
{
    int16_t current;                  /* 0.1 A */
    uint16_t disable_reasons;         /* bits */
    uint8_t last_send;                /* HAL_StatusTypeDef */
    uint8_t sent;
    uint8_t received;
    uint8_t send_errors;
} can_log_charger_detail_t;

static inline void can_log_charger_detail_pack(const can_log_charger_detail_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->current >> 8);
    d[1] = (uint8_t)m->current;
    d[2] = (uint8_t)((uint16_t)m->disable_reasons >> 8);
    d[3] = (uint8_t)m->disable_reasons;
    d[4] = (uint8_t)m->last_send;
    d[5] = (uint8_t)m->sent;
    d[6] = (uint8_t)m->received;
    d[7] = (uint8_t)m->send_errors;
}

static inline void can_log_charger_detail_unpack(const uint8_t d[8], can_log_charger_detail_t *m)
{
    m->current = (int16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->disable_reasons = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->last_send = d[4];
    m->sent = d[5];
    m->received = d[6];
    m->send_errors = d[7];
}

/* 0x6A8, from the AMS, every 500 ms */
#define CAN_ID_LOG_TEMP_CHECKS 0x6A8u
typedef struct
{
    int16_t filtered_max;             /* 0.1 C */
    int16_t max_rate;                 /* 0.1 C/s */
    bool open;
    bool short_;
    bool jump;
    bool fast_rise;
    bool filter_valid;
    uint8_t fan_reason;
    uint8_t fan_command;              /* % */
    bool fan_on;
    bool fan_driver_fault;
    bool temp_invalid;
    bool temp_fault;
    bool fan_max;
} can_log_temp_checks_t;

static inline void can_log_temp_checks_pack(const can_log_temp_checks_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->filtered_max >> 8);
    d[1] = (uint8_t)m->filtered_max;
    d[2] = (uint8_t)((uint16_t)m->max_rate >> 8);
    d[3] = (uint8_t)m->max_rate;
    d[4] = (uint8_t)((m->open ? 0x01u : 0u) |
                     (m->short_ ? 0x02u : 0u) |
                     (m->jump ? 0x04u : 0u) |
                     (m->fast_rise ? 0x08u : 0u) |
                     (m->filter_valid ? 0x10u : 0u));
    d[5] = (uint8_t)m->fan_reason;
    d[6] = (uint8_t)m->fan_command;
    d[7] = (uint8_t)((m->fan_on ? 0x01u : 0u) |
                     (m->fan_driver_fault ? 0x02u : 0u) |
                     (m->temp_invalid ? 0x04u : 0u) |
                     (m->temp_fault ? 0x08u : 0u) |
                     (m->fan_max ? 0x10u : 0u));
}

static inline void can_log_temp_checks_unpack(const uint8_t d[8], can_log_temp_checks_t *m)
{
    m->filtered_max = (int16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->max_rate = (int16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->open = (d[4] & 0x01u) != 0u;
    m->short_ = (d[4] & 0x02u) != 0u;
    m->jump = (d[4] & 0x04u) != 0u;
    m->fast_rise = (d[4] & 0x08u) != 0u;
    m->filter_valid = (d[4] & 0x10u) != 0u;
    m->fan_reason = d[5];
    m->fan_command = d[6];
    m->fan_on = (d[7] & 0x01u) != 0u;
    m->fan_driver_fault = (d[7] & 0x02u) != 0u;
    m->temp_invalid = (d[7] & 0x04u) != 0u;
    m->temp_fault = (d[7] & 0x08u) != 0u;
    m->fan_max = (d[7] & 0x10u) != 0u;
}

/* 0x6A9, from the AMS, every 500 ms: one bit for each thermistor of a segment */
#define CAN_ID_LOG_TEMP_OPEN_SHORT 0x6A9u
typedef struct
{
    uint8_t segment;                  /* from 0 */
    uint8_t sequence;                 /* as in 0x6A0 */
    uint32_t open;
    uint32_t short_;
    uint8_t open_count;
    uint8_t short_count;
} can_log_temp_open_short_t;

static inline void can_log_temp_open_short_pack(const can_log_temp_open_short_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->segment & 0x7u)) |
                     ((m->sequence & 0x1Fu) << 3));
    d[1] = (uint8_t)(m->open >> 16);
    d[2] = (uint8_t)(m->open >> 8);
    d[3] = (uint8_t)(m->open >> 0);
    d[4] = (uint8_t)(m->short_ >> 16);
    d[5] = (uint8_t)(m->short_ >> 8);
    d[6] = (uint8_t)(m->short_ >> 0);
    d[7] = (uint8_t)(((m->open_count & 0xFu)) |
                     ((m->short_count & 0xFu) << 4));
}

static inline void can_log_temp_open_short_unpack(const uint8_t d[8], can_log_temp_open_short_t *m)
{
    m->segment = (d[0]) & 0x7u;
    m->sequence = (d[0] >> 3) & 0x1Fu;
    m->open = ((uint32_t)d[1] << 16) | ((uint32_t)d[2] << 8) | d[3];
    m->short_ = ((uint32_t)d[4] << 16) | ((uint32_t)d[5] << 8) | d[6];
    m->open_count = (d[7]) & 0xFu;
    m->short_count = (d[7] >> 4) & 0xFu;
}

/* 0x6AA, from the AMS, every 500 ms: one bit for each thermistor of a segment */
#define CAN_ID_LOG_TEMP_JUMP_RISE 0x6AAu
typedef struct
{
    uint8_t segment;                  /* from 0 */
    uint8_t sequence;                 /* as in 0x6A0 */
    uint32_t jump;
    uint32_t fast_rise;
    uint8_t jump_count;
    uint8_t fast_rise_count;
} can_log_temp_jump_rise_t;

static inline void can_log_temp_jump_rise_pack(const can_log_temp_jump_rise_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->segment & 0x7u)) |
                     ((m->sequence & 0x1Fu) << 3));
    d[1] = (uint8_t)(m->jump >> 16);
    d[2] = (uint8_t)(m->jump >> 8);
    d[3] = (uint8_t)(m->jump >> 0);
    d[4] = (uint8_t)(m->fast_rise >> 16);
    d[5] = (uint8_t)(m->fast_rise >> 8);
    d[6] = (uint8_t)(m->fast_rise >> 0);
    d[7] = (uint8_t)(((m->jump_count & 0xFu)) |
                     ((m->fast_rise_count & 0xFu) << 4));
}

static inline void can_log_temp_jump_rise_unpack(const uint8_t d[8], can_log_temp_jump_rise_t *m)
{
    m->segment = (d[0]) & 0x7u;
    m->sequence = (d[0] >> 3) & 0x1Fu;
    m->jump = ((uint32_t)d[1] << 16) | ((uint32_t)d[2] << 8) | d[3];
    m->fast_rise = ((uint32_t)d[4] << 16) | ((uint32_t)d[5] << 8) | d[6];
    m->jump_count = (d[7]) & 0xFu;
    m->fast_rise_count = (d[7] >> 4) & 0xFu;
}

/* 0x6AB, from the AMS, every 500 ms: one bit for each cell of a segment */
#define CAN_ID_LOG_CELL_JUMP_STUCK 0x6ABu
typedef struct
{
    uint8_t segment;                  /* from 0 */
    uint8_t sequence;                 /* as in 0x6A0 */
    uint16_t jump;
    uint16_t stuck;
    uint8_t jump_count;
    uint8_t stuck_count;
    bool any_jump;
    bool any_stuck;
} can_log_cell_jump_stuck_t;

static inline void can_log_cell_jump_stuck_pack(const can_log_cell_jump_stuck_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->segment & 0x7u)) |
                     ((m->sequence & 0x1Fu) << 3));
    d[1] = (uint8_t)((uint16_t)m->jump >> 8);
    d[2] = (uint8_t)m->jump;
    d[3] = (uint8_t)((uint16_t)m->stuck >> 8);
    d[4] = (uint8_t)m->stuck;
    d[5] = (uint8_t)m->jump_count;
    d[6] = (uint8_t)m->stuck_count;
    d[7] = (uint8_t)((m->any_jump ? 0x01u : 0u) |
                     (m->any_stuck ? 0x02u : 0u));
}

static inline void can_log_cell_jump_stuck_unpack(const uint8_t d[8], can_log_cell_jump_stuck_t *m)
{
    m->segment = (d[0]) & 0x7u;
    m->sequence = (d[0] >> 3) & 0x1Fu;
    m->jump = (uint16_t)(((uint16_t)d[1] << 8) | d[2]);
    m->stuck = (uint16_t)(((uint16_t)d[3] << 8) | d[4]);
    m->jump_count = d[5];
    m->stuck_count = d[6];
    m->any_jump = (d[7] & 0x01u) != 0u;
    m->any_stuck = (d[7] & 0x02u) != 0u;
}

/* 0x6AC, from the AMS, every 500 ms */
#define CAN_ID_LOG_RTOS_MEMORY 0x6ACu
typedef struct
{
    uint16_t heap_free;               /* 16 bytes */
    uint16_t heap_least;              /* 16 bytes */
    uint16_t stack_low;               /* one bit for each task */
    uint8_t stack_least;              /* words */
    bool fault;
    bool stack_warning;
    bool heap_warning;
    bool stack_overflow;
    bool out_of_heap;
    bool assert_failed;
    bool stack_critical;
} can_log_rtos_memory_t;

static inline void can_log_rtos_memory_pack(const can_log_rtos_memory_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->heap_free >> 8);
    d[1] = (uint8_t)m->heap_free;
    d[2] = (uint8_t)((uint16_t)m->heap_least >> 8);
    d[3] = (uint8_t)m->heap_least;
    d[4] = (uint8_t)((uint16_t)m->stack_low >> 8);
    d[5] = (uint8_t)m->stack_low;
    d[6] = (uint8_t)m->stack_least;
    d[7] = (uint8_t)((m->fault ? 0x01u : 0u) |
                     (m->stack_warning ? 0x02u : 0u) |
                     (m->heap_warning ? 0x04u : 0u) |
                     (m->stack_overflow ? 0x08u : 0u) |
                     (m->out_of_heap ? 0x10u : 0u) |
                     (m->assert_failed ? 0x20u : 0u) |
                     (m->stack_critical ? 0x40u : 0u));
}

static inline void can_log_rtos_memory_unpack(const uint8_t d[8], can_log_rtos_memory_t *m)
{
    m->heap_free = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->heap_least = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->stack_low = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->stack_least = d[6];
    m->fault = (d[7] & 0x01u) != 0u;
    m->stack_warning = (d[7] & 0x02u) != 0u;
    m->heap_warning = (d[7] & 0x04u) != 0u;
    m->stack_overflow = (d[7] & 0x08u) != 0u;
    m->out_of_heap = (d[7] & 0x10u) != 0u;
    m->assert_failed = (d[7] & 0x20u) != 0u;
    m->stack_critical = (d[7] & 0x40u) != 0u;
}

/* 0x6AD, from the AMS, every 500 ms: comes before the frames of each segment */
#define CAN_ID_LOG_SNAPSHOT 0x6ADu
typedef struct
{
    uint8_t version;                  /* 2 */
    uint8_t sequence;
    uint8_t part;                     /* segment from 0, part 0 also has 0x690 to 0x69F */
    uint8_t parts;
    uint32_t measurement_sequence;
} can_log_snapshot_t;

static inline void can_log_snapshot_pack(const can_log_snapshot_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->version;
    d[1] = (uint8_t)m->sequence;
    d[2] = (uint8_t)m->part;
    d[3] = (uint8_t)m->parts;
    d[4] = (uint8_t)((uint32_t)m->measurement_sequence >> 24);
    d[5] = (uint8_t)((uint32_t)m->measurement_sequence >> 16);
    d[6] = (uint8_t)((uint32_t)m->measurement_sequence >> 8);
    d[7] = (uint8_t)m->measurement_sequence;
}

static inline void can_log_snapshot_unpack(const uint8_t d[8], can_log_snapshot_t *m)
{
    m->version = d[0];
    m->sequence = d[1];
    m->part = d[2];
    m->parts = d[3];
    m->measurement_sequence = ((uint32_t)d[4] << 24) | ((uint32_t)d[5] << 16) | ((uint32_t)d[6] << 8) | d[7];
}

/* 0x6AE, from the AMS, every 500 ms: ADBMS2950, only a build with it. -32768 or 65535 when not valid */
#define CAN_ID_LOG_PACK_MONITOR_SAMPLE 0x6AEu
typedef struct
{
    int16_t current_1;                /* 0.01 A */
    int16_t current_2;                /* 0.01 A */
    uint16_t voltage_1;               /* 0.1 V */
    uint16_t voltage_2;               /* 0.1 V */
} can_log_pack_monitor_sample_t;

static inline void can_log_pack_monitor_sample_pack(const can_log_pack_monitor_sample_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->current_1 >> 8);
    d[1] = (uint8_t)m->current_1;
    d[2] = (uint8_t)((uint16_t)m->current_2 >> 8);
    d[3] = (uint8_t)m->current_2;
    d[4] = (uint8_t)((uint16_t)m->voltage_1 >> 8);
    d[5] = (uint8_t)m->voltage_1;
    d[6] = (uint8_t)((uint16_t)m->voltage_2 >> 8);
    d[7] = (uint8_t)m->voltage_2;
}

static inline void can_log_pack_monitor_sample_unpack(const uint8_t d[8], can_log_pack_monitor_sample_t *m)
{
    m->current_1 = (int16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->current_2 = (int16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->voltage_1 = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->voltage_2 = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x6AF, from the AMS, every 500 ms: ADBMS2950, only a build with it */
#define CAN_ID_LOG_PACK_MONITOR_HEALTH 0x6AFu
typedef struct
{
    bool initialized;
    bool id_valid;
    bool config_valid;
    bool sample_valid;
    bool current_valid;
    bool voltage_valid;
    bool reference_up;
    bool snapshot;
    uint8_t stage;
    uint8_t reason;
    uint8_t device;
    uint16_t conversions;
    uint16_t age;                     /* ms */
} can_log_pack_monitor_health_t;

static inline void can_log_pack_monitor_health_pack(const can_log_pack_monitor_health_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((m->initialized ? 0x01u : 0u) |
                     (m->id_valid ? 0x02u : 0u) |
                     (m->config_valid ? 0x04u : 0u) |
                     (m->sample_valid ? 0x08u : 0u) |
                     (m->current_valid ? 0x10u : 0u) |
                     (m->voltage_valid ? 0x20u : 0u) |
                     (m->reference_up ? 0x40u : 0u) |
                     (m->snapshot ? 0x80u : 0u));
    d[1] = (uint8_t)m->stage;
    d[2] = (uint8_t)m->reason;
    d[3] = (uint8_t)m->device;
    d[4] = (uint8_t)((uint16_t)m->conversions >> 8);
    d[5] = (uint8_t)m->conversions;
    d[6] = (uint8_t)((uint16_t)m->age >> 8);
    d[7] = (uint8_t)m->age;
}

static inline void can_log_pack_monitor_health_unpack(const uint8_t d[8], can_log_pack_monitor_health_t *m)
{
    m->initialized = (d[0] & 0x01u) != 0u;
    m->id_valid = (d[0] & 0x02u) != 0u;
    m->config_valid = (d[0] & 0x04u) != 0u;
    m->sample_valid = (d[0] & 0x08u) != 0u;
    m->current_valid = (d[0] & 0x10u) != 0u;
    m->voltage_valid = (d[0] & 0x20u) != 0u;
    m->reference_up = (d[0] & 0x40u) != 0u;
    m->snapshot = (d[0] & 0x80u) != 0u;
    m->stage = d[1];
    m->reason = d[2];
    m->device = d[3];
    m->conversions = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->age = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x6B0, from the AMS, every 500 ms: ADBMS2950, only a build with it */
#define CAN_ID_LOG_PACK_MONITOR_RAW 0x6B0u
typedef struct
{
    int32_t current_1;                /* converter counts */
    int16_t voltage_1;                /* converter counts */
    uint8_t phase;
    uint8_t calibration;
} can_log_pack_monitor_raw_t;

static inline void can_log_pack_monitor_raw_pack(const can_log_pack_monitor_raw_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint32_t)m->current_1 >> 24);
    d[1] = (uint8_t)((uint32_t)m->current_1 >> 16);
    d[2] = (uint8_t)((uint32_t)m->current_1 >> 8);
    d[3] = (uint8_t)m->current_1;
    d[4] = (uint8_t)((uint16_t)m->voltage_1 >> 8);
    d[5] = (uint8_t)m->voltage_1;
    d[6] = (uint8_t)m->phase;
    d[7] = (uint8_t)m->calibration;
}

static inline void can_log_pack_monitor_raw_unpack(const uint8_t d[8], can_log_pack_monitor_raw_t *m)
{
    m->current_1 = (int32_t)(((uint32_t)d[0] << 24) | ((uint32_t)d[1] << 16) | ((uint32_t)d[2] << 8) | d[3]);
    m->voltage_1 = (int16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->phase = d[6];
    m->calibration = d[7];
}

/* 0x6B1, from the AMS: the telemetry of 2025, only with AMS_ENABLE_LEGACY_CAN_TELEMETRY, never in the car */
#define CAN_ID_LOG_OLD_PAGES 0x6B1u
typedef struct
{
    uint16_t number;                  /* what the three words are, see app/can/can_ecu_frames.c */
    uint16_t word_0;
    uint16_t word_1;
    uint16_t word_2;
} can_log_old_pages_t;

static inline void can_log_old_pages_pack(const can_log_old_pages_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->number >> 8);
    d[1] = (uint8_t)m->number;
    d[2] = (uint8_t)((uint16_t)m->word_0 >> 8);
    d[3] = (uint8_t)m->word_0;
    d[4] = (uint8_t)((uint16_t)m->word_1 >> 8);
    d[5] = (uint8_t)m->word_1;
    d[6] = (uint8_t)((uint16_t)m->word_2 >> 8);
    d[7] = (uint8_t)m->word_2;
}

static inline void can_log_old_pages_unpack(const uint8_t d[8], can_log_old_pages_t *m)
{
    m->number = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->word_0 = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->word_1 = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->word_2 = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x6B2, from the AMS, every 500 ms: the segment that sets the limit */
#define CAN_ID_LOG_ESTIMATOR 0x6B2u
typedef struct
{
    uint8_t segment;                  /* from 0 */
    bool valid;
    bool hil_source;
    bool fault;
    bool stale;
    bool clamped;
    bool only_counting;               /* charge from current only */
    bool model_clamped;
    bool soh_advisory;
    uint16_t charge;                  /* 0.01 % */
    int16_t innovation;               /* mV */
    uint16_t r0;                      /* 0.01 mOhm */
} can_log_estimator_t;

static inline void can_log_estimator_pack(const can_log_estimator_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->segment;
    d[1] = (uint8_t)((m->valid ? 0x01u : 0u) |
                     (m->hil_source ? 0x02u : 0u) |
                     (m->fault ? 0x04u : 0u) |
                     (m->stale ? 0x08u : 0u) |
                     (m->clamped ? 0x10u : 0u) |
                     (m->only_counting ? 0x20u : 0u) |
                     (m->model_clamped ? 0x40u : 0u) |
                     (m->soh_advisory ? 0x80u : 0u));
    d[2] = (uint8_t)((uint16_t)m->charge >> 8);
    d[3] = (uint8_t)m->charge;
    d[4] = (uint8_t)((uint16_t)m->innovation >> 8);
    d[5] = (uint8_t)m->innovation;
    d[6] = (uint8_t)((uint16_t)m->r0 >> 8);
    d[7] = (uint8_t)m->r0;
}

static inline void can_log_estimator_unpack(const uint8_t d[8], can_log_estimator_t *m)
{
    m->segment = d[0];
    m->valid = (d[1] & 0x01u) != 0u;
    m->hil_source = (d[1] & 0x02u) != 0u;
    m->fault = (d[1] & 0x04u) != 0u;
    m->stale = (d[1] & 0x08u) != 0u;
    m->clamped = (d[1] & 0x10u) != 0u;
    m->only_counting = (d[1] & 0x20u) != 0u;
    m->model_clamped = (d[1] & 0x40u) != 0u;
    m->soh_advisory = (d[1] & 0x80u) != 0u;
    m->charge = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->innovation = (int16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->r0 = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x6B3, from the AMS, every 500 ms */
#define CAN_ID_LOG_CAN_SEND 0x6B3u
typedef struct
{
    uint16_t late_protected;
    uint16_t replaced_detail;
    uint16_t dropped_detail;          /* after a bus-off */
    uint8_t replaced_protected;
    bool suspended;
    bool latched_inhibit;
    bool bus_off;
    bool recovering;
    bool detail_overflow;
    bool commit_rejected;
} can_log_can_send_t;

static inline void can_log_can_send_pack(const can_log_can_send_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->late_protected >> 8);
    d[1] = (uint8_t)m->late_protected;
    d[2] = (uint8_t)((uint16_t)m->replaced_detail >> 8);
    d[3] = (uint8_t)m->replaced_detail;
    d[4] = (uint8_t)((uint16_t)m->dropped_detail >> 8);
    d[5] = (uint8_t)m->dropped_detail;
    d[6] = (uint8_t)m->replaced_protected;
    d[7] = (uint8_t)((m->suspended ? 0x01u : 0u) |
                     (m->latched_inhibit ? 0x02u : 0u) |
                     (m->bus_off ? 0x04u : 0u) |
                     (m->recovering ? 0x08u : 0u) |
                     (m->detail_overflow ? 0x10u : 0u) |
                     (m->commit_rejected ? 0x20u : 0u));
}

static inline void can_log_can_send_unpack(const uint8_t d[8], can_log_can_send_t *m)
{
    m->late_protected = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->replaced_detail = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->dropped_detail = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->replaced_protected = d[6];
    m->suspended = (d[7] & 0x01u) != 0u;
    m->latched_inhibit = (d[7] & 0x02u) != 0u;
    m->bus_off = (d[7] & 0x04u) != 0u;
    m->recovering = (d[7] & 0x08u) != 0u;
    m->detail_overflow = (d[7] & 0x10u) != 0u;
    m->commit_rejected = (d[7] & 0x20u) != 0u;
}

/* 0x6B4, from the AMS, every 500 ms */
#define CAN_ID_LOG_ESTIMATOR_VOLTAGE 0x6B4u
typedef struct
{
    uint8_t segment;                  /* from 0 */
    bool raw_valid;
    bool avg8_valid;
    bool iir_valid;
    uint8_t source;                   /* AMS_ESTIMATOR_VOLTAGE_SOURCE */
    int16_t avg8_minus_raw;           /* mV */
    int16_t iir_minus_raw;            /* mV */
    uint16_t sequence;                /* of the measurement */
} can_log_estimator_voltage_t;

static inline void can_log_estimator_voltage_pack(const can_log_estimator_voltage_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->segment;
    d[1] = (uint8_t)((m->raw_valid ? 0x01u : 0u) |
                     (m->avg8_valid ? 0x02u : 0u) |
                     (m->iir_valid ? 0x04u : 0u) |
                     ((m->source & 0x3u) << 4));
    d[2] = (uint8_t)((uint16_t)m->avg8_minus_raw >> 8);
    d[3] = (uint8_t)m->avg8_minus_raw;
    d[4] = (uint8_t)((uint16_t)m->iir_minus_raw >> 8);
    d[5] = (uint8_t)m->iir_minus_raw;
    d[6] = (uint8_t)((uint16_t)m->sequence >> 8);
    d[7] = (uint8_t)m->sequence;
}

static inline void can_log_estimator_voltage_unpack(const uint8_t d[8], can_log_estimator_voltage_t *m)
{
    m->segment = d[0];
    m->raw_valid = (d[1] & 0x01u) != 0u;
    m->avg8_valid = (d[1] & 0x02u) != 0u;
    m->iir_valid = (d[1] & 0x04u) != 0u;
    m->source = (d[1] >> 4) & 0x3u;
    m->avg8_minus_raw = (int16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->iir_minus_raw = (int16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->sequence = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x6B5, from the AMS, every 100 ms: 0x6B5 to 0x6C0 only with AMS_ENABLE_TUNING_CAN */
#define CAN_ID_LOG_EKF_STATE 0x6B5u
typedef struct
{
    uint8_t segment;                  /* from 0 */
    uint8_t sequence;
    uint16_t charge;                  /* 0.01 % */
    int16_t vp1;                      /* mV */
    int16_t vp2;                      /* mV */
} can_log_ekf_state_t;

static inline void can_log_ekf_state_pack(const can_log_ekf_state_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->segment;
    d[1] = (uint8_t)m->sequence;
    d[2] = (uint8_t)((uint16_t)m->charge >> 8);
    d[3] = (uint8_t)m->charge;
    d[4] = (uint8_t)((uint16_t)m->vp1 >> 8);
    d[5] = (uint8_t)m->vp1;
    d[6] = (uint8_t)((uint16_t)m->vp2 >> 8);
    d[7] = (uint8_t)m->vp2;
}

static inline void can_log_ekf_state_unpack(const uint8_t d[8], can_log_ekf_state_t *m)
{
    m->segment = d[0];
    m->sequence = d[1];
    m->charge = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->vp1 = (int16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->vp2 = (int16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x6B6, from the AMS, every 100 ms */
#define CAN_ID_LOG_EKF_MODEL 0x6B6u
typedef struct
{
    uint8_t segment;                  /* from 0 */
    uint8_t sequence;
    uint16_t measured;                /* mV, segment voltage */
    uint16_t predicted;               /* mV */
    int16_t innovation;               /* mV */
} can_log_ekf_model_t;

static inline void can_log_ekf_model_pack(const can_log_ekf_model_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->segment;
    d[1] = (uint8_t)m->sequence;
    d[2] = (uint8_t)((uint16_t)m->measured >> 8);
    d[3] = (uint8_t)m->measured;
    d[4] = (uint8_t)((uint16_t)m->predicted >> 8);
    d[5] = (uint8_t)m->predicted;
    d[6] = (uint8_t)((uint16_t)m->innovation >> 8);
    d[7] = (uint8_t)m->innovation;
}

static inline void can_log_ekf_model_unpack(const uint8_t d[8], can_log_ekf_model_t *m)
{
    m->segment = d[0];
    m->sequence = d[1];
    m->measured = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->predicted = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->innovation = (int16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x6B7, from the AMS, every 500 ms */
#define CAN_ID_LOG_EKF_COVARIANCE 0x6B7u
typedef struct
{
    uint8_t segment;                  /* from 0 */
    uint8_t sequence;
    uint8_t page;
    uint16_t p_soc;                   /* 1e-09 */
    uint16_t p_vp1;                   /* 1e-09 V2 */
    uint16_t p_vp2;                   /* 1e-09 V2 */
    uint16_t p_r0;                    /* 1e-12 Ohm2 */
    uint16_t measurement_noise;       /* 1e-09 V2 */
    uint16_t dt_clamps;
    uint16_t innovation_rejects;
    uint16_t fault_flags;             /* AMS_EKF_FAULT_* bits */
    uint16_t innovation_sigma;        /* mV */
    int16_t p_soc_vp1;                /* 1e-07 V */
    int16_t p_soc_vp2;                /* 1e-07 V */
    int16_t p_vp1_vp2;                /* 1e-07 V2 */
} can_log_ekf_covariance_t;

static inline void can_log_ekf_covariance_pack(const can_log_ekf_covariance_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->segment;
    d[1] = (uint8_t)(((m->sequence & 0x3Fu)) |
                     ((m->page & 0x3u) << 6));
    d[2] = (uint8_t)(((m->page == 0u) ? ((uint8_t)((uint16_t)m->p_soc >> 8)) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)((uint16_t)m->p_r0 >> 8)) : 0u) |
                     ((m->page == 2u) ? ((uint8_t)((uint16_t)m->innovation_rejects >> 8)) : 0u) |
                     ((m->page == 3u) ? ((uint8_t)((uint16_t)m->p_soc_vp1 >> 8)) : 0u));
    d[3] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->p_soc) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)m->p_r0) : 0u) |
                     ((m->page == 2u) ? ((uint8_t)m->innovation_rejects) : 0u) |
                     ((m->page == 3u) ? ((uint8_t)m->p_soc_vp1) : 0u));
    d[4] = (uint8_t)(((m->page == 0u) ? ((uint8_t)((uint16_t)m->p_vp1 >> 8)) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)((uint16_t)m->measurement_noise >> 8)) : 0u) |
                     ((m->page == 2u) ? ((uint8_t)((uint16_t)m->fault_flags >> 8)) : 0u) |
                     ((m->page == 3u) ? ((uint8_t)((uint16_t)m->p_soc_vp2 >> 8)) : 0u));
    d[5] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->p_vp1) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)m->measurement_noise) : 0u) |
                     ((m->page == 2u) ? ((uint8_t)m->fault_flags) : 0u) |
                     ((m->page == 3u) ? ((uint8_t)m->p_soc_vp2) : 0u));
    d[6] = (uint8_t)(((m->page == 0u) ? ((uint8_t)((uint16_t)m->p_vp2 >> 8)) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)((uint16_t)m->dt_clamps >> 8)) : 0u) |
                     ((m->page == 2u) ? ((uint8_t)((uint16_t)m->innovation_sigma >> 8)) : 0u) |
                     ((m->page == 3u) ? ((uint8_t)((uint16_t)m->p_vp1_vp2 >> 8)) : 0u));
    d[7] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->p_vp2) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)m->dt_clamps) : 0u) |
                     ((m->page == 2u) ? ((uint8_t)m->innovation_sigma) : 0u) |
                     ((m->page == 3u) ? ((uint8_t)m->p_vp1_vp2) : 0u));
}

static inline void can_log_ekf_covariance_unpack(const uint8_t d[8], can_log_ekf_covariance_t *m)
{
    const uint32_t page = (d[1] >> 6u) & 3u;
    *m = (can_log_ekf_covariance_t){0};
    m->segment = d[0];
    m->sequence = (d[1]) & 0x3Fu;
    m->page = (d[1] >> 6) & 0x3u;
    if(page == 0u) { m->p_soc = (uint16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 0u) { m->p_vp1 = (uint16_t)(((uint16_t)d[4] << 8) | d[5]); }
    if(page == 0u) { m->p_vp2 = (uint16_t)(((uint16_t)d[6] << 8) | d[7]); }
    if(page == 1u) { m->p_r0 = (uint16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 1u) { m->measurement_noise = (uint16_t)(((uint16_t)d[4] << 8) | d[5]); }
    if(page == 1u) { m->dt_clamps = (uint16_t)(((uint16_t)d[6] << 8) | d[7]); }
    if(page == 2u) { m->innovation_rejects = (uint16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 2u) { m->fault_flags = (uint16_t)(((uint16_t)d[4] << 8) | d[5]); }
    if(page == 2u) { m->innovation_sigma = (uint16_t)(((uint16_t)d[6] << 8) | d[7]); }
    if(page == 3u) { m->p_soc_vp1 = (int16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 3u) { m->p_soc_vp2 = (int16_t)(((uint16_t)d[4] << 8) | d[5]); }
    if(page == 3u) { m->p_vp1_vp2 = (int16_t)(((uint16_t)d[6] << 8) | d[7]); }
}

/* 0x6B8, from the AMS, every 500 ms */
#define CAN_ID_LOG_EKF_SOH 0x6B8u
typedef struct
{
    uint8_t segment;                  /* from 0 */
    uint8_t sequence;
    bool page;
    uint16_t r0;                      /* uOhm */
    uint16_t growth;                  /* 0.0001 */
    uint8_t confidence;               /* % */
    bool valid;
    uint8_t status;
    bool update_rejected;
    uint16_t reference_r0;            /* uOhm */
    uint16_t r0_variance;             /* 1e-12 Ohm2 */
    uint16_t reject_flags;
} can_log_ekf_soh_t;

static inline void can_log_ekf_soh_pack(const can_log_ekf_soh_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->segment;
    d[1] = (uint8_t)(((m->sequence & 0x7Fu)) |
                     (m->page ? 0x80u : 0u));
    d[2] = (uint8_t)(((m->page == 0u) ? ((uint8_t)((uint16_t)m->r0 >> 8)) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)((uint16_t)m->reference_r0 >> 8)) : 0u));
    d[3] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->r0) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)m->reference_r0) : 0u));
    d[4] = (uint8_t)(((m->page == 0u) ? ((uint8_t)((uint16_t)m->growth >> 8)) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)((uint16_t)m->r0_variance >> 8)) : 0u));
    d[5] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->growth) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)m->r0_variance) : 0u));
    d[6] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->confidence) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)((uint16_t)m->reject_flags >> 8)) : 0u));
    d[7] = (uint8_t)(((m->page == 0u) ? ((m->valid ? 0x01u : 0u)) : 0u) |
                     ((m->page == 0u) ? (((m->status & 0xFu) << 1)) : 0u) |
                     ((m->page == 0u) ? ((m->update_rejected ? 0x20u : 0u)) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)m->reject_flags) : 0u));
}

static inline void can_log_ekf_soh_unpack(const uint8_t d[8], can_log_ekf_soh_t *m)
{
    const uint32_t page = (d[1] >> 7u) & 1u;
    *m = (can_log_ekf_soh_t){0};
    m->segment = d[0];
    m->sequence = (d[1]) & 0x7Fu;
    m->page = (d[1] & 0x80u) != 0u;
    if(page == 0u) { m->r0 = (uint16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 0u) { m->growth = (uint16_t)(((uint16_t)d[4] << 8) | d[5]); }
    if(page == 0u) { m->confidence = d[6]; }
    if(page == 0u) { m->valid = (d[7] & 0x01u) != 0u; }
    if(page == 0u) { m->status = (d[7] >> 1) & 0xFu; }
    if(page == 0u) { m->update_rejected = (d[7] & 0x20u) != 0u; }
    if(page == 1u) { m->reference_r0 = (uint16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 1u) { m->r0_variance = (uint16_t)(((uint16_t)d[4] << 8) | d[5]); }
    if(page == 1u) { m->reject_flags = (uint16_t)(((uint16_t)d[6] << 8) | d[7]); }
}

/* 0x6B9, from the AMS, every 500 ms */
#define CAN_ID_LOG_EKF_INPUTS 0x6B9u
typedef struct
{
    uint8_t segment;                  /* from 0 */
    uint8_t sequence;
    uint8_t page;
    uint16_t voltage_raw;             /* mV */
    uint16_t voltage_avg8;            /* mV */
    uint16_t voltage_iir;             /* mV */
    int16_t pack_current;             /* 0.1 A */
    int16_t surface_temp;             /* 0.1 C */
    int16_t core_temp;                /* 0.1 C */
    uint16_t measurement_sequence;
    uint16_t current_sequence;
    uint8_t measurement_age;          /* 10 ms */
    uint8_t current_age;              /* 10 ms */
    uint8_t fresh_temps;
    uint8_t model_domain;             /* AMS_EKF_MODEL_DOMAIN_* bits */
    uint16_t covariance_repairs;
    uint8_t soh_accepted;
    uint8_t soh_rejected;
} can_log_ekf_inputs_t;

static inline void can_log_ekf_inputs_pack(const can_log_ekf_inputs_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->segment;
    d[1] = (uint8_t)(((m->sequence & 0x3Fu)) |
                     ((m->page & 0x3u) << 6));
    d[2] = (uint8_t)(((m->page == 0u) ? ((uint8_t)((uint16_t)m->voltage_raw >> 8)) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)((uint16_t)m->pack_current >> 8)) : 0u) |
                     ((m->page == 2u) ? ((uint8_t)((uint16_t)m->measurement_sequence >> 8)) : 0u) |
                     ((m->page == 3u) ? ((uint8_t)m->fresh_temps) : 0u));
    d[3] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->voltage_raw) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)m->pack_current) : 0u) |
                     ((m->page == 2u) ? ((uint8_t)m->measurement_sequence) : 0u) |
                     ((m->page == 3u) ? ((uint8_t)m->model_domain) : 0u));
    d[4] = (uint8_t)(((m->page == 0u) ? ((uint8_t)((uint16_t)m->voltage_avg8 >> 8)) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)((uint16_t)m->surface_temp >> 8)) : 0u) |
                     ((m->page == 2u) ? ((uint8_t)((uint16_t)m->current_sequence >> 8)) : 0u) |
                     ((m->page == 3u) ? ((uint8_t)((uint16_t)m->covariance_repairs >> 8)) : 0u));
    d[5] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->voltage_avg8) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)m->surface_temp) : 0u) |
                     ((m->page == 2u) ? ((uint8_t)m->current_sequence) : 0u) |
                     ((m->page == 3u) ? ((uint8_t)m->covariance_repairs) : 0u));
    d[6] = (uint8_t)(((m->page == 0u) ? ((uint8_t)((uint16_t)m->voltage_iir >> 8)) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)((uint16_t)m->core_temp >> 8)) : 0u) |
                     ((m->page == 2u) ? ((uint8_t)m->measurement_age) : 0u) |
                     ((m->page == 3u) ? ((uint8_t)m->soh_accepted) : 0u));
    d[7] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->voltage_iir) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)m->core_temp) : 0u) |
                     ((m->page == 2u) ? ((uint8_t)m->current_age) : 0u) |
                     ((m->page == 3u) ? ((uint8_t)m->soh_rejected) : 0u));
}

static inline void can_log_ekf_inputs_unpack(const uint8_t d[8], can_log_ekf_inputs_t *m)
{
    const uint32_t page = (d[1] >> 6u) & 3u;
    *m = (can_log_ekf_inputs_t){0};
    m->segment = d[0];
    m->sequence = (d[1]) & 0x3Fu;
    m->page = (d[1] >> 6) & 0x3u;
    if(page == 0u) { m->voltage_raw = (uint16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 0u) { m->voltage_avg8 = (uint16_t)(((uint16_t)d[4] << 8) | d[5]); }
    if(page == 0u) { m->voltage_iir = (uint16_t)(((uint16_t)d[6] << 8) | d[7]); }
    if(page == 1u) { m->pack_current = (int16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 1u) { m->surface_temp = (int16_t)(((uint16_t)d[4] << 8) | d[5]); }
    if(page == 1u) { m->core_temp = (int16_t)(((uint16_t)d[6] << 8) | d[7]); }
    if(page == 2u) { m->measurement_sequence = (uint16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 2u) { m->current_sequence = (uint16_t)(((uint16_t)d[4] << 8) | d[5]); }
    if(page == 2u) { m->measurement_age = d[6]; }
    if(page == 2u) { m->current_age = d[7]; }
    if(page == 3u) { m->fresh_temps = d[2]; }
    if(page == 3u) { m->model_domain = d[3]; }
    if(page == 3u) { m->covariance_repairs = (uint16_t)(((uint16_t)d[4] << 8) | d[5]); }
    if(page == 3u) { m->soh_accepted = d[6]; }
    if(page == 3u) { m->soh_rejected = d[7]; }
}

/* 0x6BA, from the AMS, every 200 ms: 0x6BA to 0x6BC, 0x6BE and 0x6C0: horizon 0 to 3 is 0.1, 1, 10 and 30 s */
#define CAN_ID_LOG_LIMIT_DISCHARGE 0x6BAu
typedef struct
{
    uint8_t horizon;
    uint8_t sequence;
    int16_t model;                    /* 0.1 A */
    int16_t after_strategy;           /* 0.1 A */
    int16_t final;                    /* 0.1 A */
} can_log_limit_discharge_t;

static inline void can_log_limit_discharge_pack(const can_log_limit_discharge_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->horizon;
    d[1] = (uint8_t)m->sequence;
    d[2] = (uint8_t)((uint16_t)m->model >> 8);
    d[3] = (uint8_t)m->model;
    d[4] = (uint8_t)((uint16_t)m->after_strategy >> 8);
    d[5] = (uint8_t)m->after_strategy;
    d[6] = (uint8_t)((uint16_t)m->final >> 8);
    d[7] = (uint8_t)m->final;
}

static inline void can_log_limit_discharge_unpack(const uint8_t d[8], can_log_limit_discharge_t *m)
{
    m->horizon = d[0];
    m->sequence = d[1];
    m->model = (int16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->after_strategy = (int16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->final = (int16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x6BB, from the AMS, every 200 ms */
#define CAN_ID_LOG_LIMIT_CHARGE 0x6BBu
typedef can_log_limit_discharge_t can_log_limit_charge_t;

static inline void can_log_limit_charge_pack(const can_log_limit_charge_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->horizon;
    d[1] = (uint8_t)m->sequence;
    d[2] = (uint8_t)((uint16_t)m->model >> 8);
    d[3] = (uint8_t)m->model;
    d[4] = (uint8_t)((uint16_t)m->after_strategy >> 8);
    d[5] = (uint8_t)m->after_strategy;
    d[6] = (uint8_t)((uint16_t)m->final >> 8);
    d[7] = (uint8_t)m->final;
}

static inline void can_log_limit_charge_unpack(const uint8_t d[8], can_log_limit_charge_t *m)
{
    m->horizon = d[0];
    m->sequence = d[1];
    m->model = (int16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->after_strategy = (int16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->final = (int16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x6BC, from the AMS, every 200 ms */
#define CAN_ID_LOG_LIMIT_BINDING 0x6BCu
typedef struct
{
    uint8_t horizon;
    uint8_t page;
    uint8_t sequence;
    uint8_t discharge_binding;        /* ams_sop_binding_t: what limits */
    uint8_t discharge_segment;
    uint8_t discharge_cell;
    uint8_t charge_binding;           /* ams_sop_binding_t */
    uint8_t charge_segment;
    uint8_t charge_cell;
    uint16_t discharge_min_cell;      /* mV */
    uint16_t charge_max_cell;         /* mV */
    int16_t discharge_power;          /* 0.1 kW */
} can_log_limit_binding_t;

static inline void can_log_limit_binding_pack(const can_log_limit_binding_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->horizon & 0xFu)) |
                     ((m->page & 0xFu) << 4));
    d[1] = (uint8_t)m->sequence;
    d[2] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->discharge_binding) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)((uint16_t)m->discharge_min_cell >> 8)) : 0u));
    d[3] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->discharge_segment) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)m->discharge_min_cell) : 0u));
    d[4] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->discharge_cell) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)((uint16_t)m->charge_max_cell >> 8)) : 0u));
    d[5] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->charge_binding) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)m->charge_max_cell) : 0u));
    d[6] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->charge_segment) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)((uint16_t)m->discharge_power >> 8)) : 0u));
    d[7] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->charge_cell) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)m->discharge_power) : 0u));
}

static inline void can_log_limit_binding_unpack(const uint8_t d[8], can_log_limit_binding_t *m)
{
    const uint32_t page = (d[0] >> 4u) & 15u;
    *m = (can_log_limit_binding_t){0};
    m->horizon = (d[0]) & 0xFu;
    m->page = (d[0] >> 4) & 0xFu;
    m->sequence = d[1];
    if(page == 0u) { m->discharge_binding = d[2]; }
    if(page == 0u) { m->discharge_segment = d[3]; }
    if(page == 0u) { m->discharge_cell = d[4]; }
    if(page == 0u) { m->charge_binding = d[5]; }
    if(page == 0u) { m->charge_segment = d[6]; }
    if(page == 0u) { m->charge_cell = d[7]; }
    if(page == 1u) { m->discharge_min_cell = (uint16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 1u) { m->charge_max_cell = (uint16_t)(((uint16_t)d[4] << 8) | d[5]); }
    if(page == 1u) { m->discharge_power = (int16_t)(((uint16_t)d[6] << 8) | d[7]); }
}

/* 0x6BD, from the AMS, every 200 ms */
#define CAN_ID_LOG_FUSE 0x6BDu
typedef struct
{
    uint8_t page;
    bool valid;
    bool authority_valid;
    bool budget_used;
    uint16_t utilization;             /* 0.0001 */
    int16_t temperature;              /* 0.1 C */
    uint16_t derating;                /* 0.0001 */
    uint8_t reasons_low;
    int16_t effective_current;        /* 0.1 A */
    int16_t equivalent_current;       /* 0.1 A, at 25 C */
    uint16_t melt_time;               /* 0.1 s */
    uint8_t sequence;
    uint16_t reasons;
    uint16_t typical_melt_time;       /* 0.1 s */
} can_log_fuse_t;

static inline void can_log_fuse_pack(const can_log_fuse_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->page;
    d[1] = (uint8_t)(((m->page == 0u) ? ((m->valid ? 0x01u : 0u)) : 0u) |
                     ((m->page == 0u) ? ((m->authority_valid ? 0x02u : 0u)) : 0u) |
                     ((m->page == 0u) ? ((m->budget_used ? 0x04u : 0u)) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)m->reasons_low) : 0u) |
                     ((m->page == 2u) ? ((uint8_t)m->sequence) : 0u));
    d[2] = (uint8_t)(((m->page == 0u) ? ((uint8_t)((uint16_t)m->utilization >> 8)) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)((uint16_t)m->effective_current >> 8)) : 0u) |
                     ((m->page == 2u) ? ((uint8_t)((uint16_t)m->reasons >> 8)) : 0u));
    d[3] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->utilization) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)m->effective_current) : 0u) |
                     ((m->page == 2u) ? ((uint8_t)m->reasons) : 0u));
    d[4] = (uint8_t)(((m->page == 0u) ? ((uint8_t)((uint16_t)m->temperature >> 8)) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)((uint16_t)m->equivalent_current >> 8)) : 0u) |
                     ((m->page == 2u) ? ((uint8_t)((uint16_t)m->typical_melt_time >> 8)) : 0u));
    d[5] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->temperature) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)m->equivalent_current) : 0u) |
                     ((m->page == 2u) ? ((uint8_t)m->typical_melt_time) : 0u));
    d[6] = (uint8_t)(((m->page == 0u) ? ((uint8_t)((uint16_t)m->derating >> 8)) : 0u) |
                     ((m->page == 1u || m->page == 2u) ? ((uint8_t)((uint16_t)m->melt_time >> 8)) : 0u));
    d[7] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->derating) : 0u) |
                     ((m->page == 1u || m->page == 2u) ? ((uint8_t)m->melt_time) : 0u));
}

static inline void can_log_fuse_unpack(const uint8_t d[8], can_log_fuse_t *m)
{
    const uint32_t page = (d[0] >> 0u) & 255u;
    *m = (can_log_fuse_t){0};
    m->page = d[0];
    if(page == 0u) { m->valid = (d[1] & 0x01u) != 0u; }
    if(page == 0u) { m->authority_valid = (d[1] & 0x02u) != 0u; }
    if(page == 0u) { m->budget_used = (d[1] & 0x04u) != 0u; }
    if(page == 0u) { m->utilization = (uint16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 0u) { m->temperature = (int16_t)(((uint16_t)d[4] << 8) | d[5]); }
    if(page == 0u) { m->derating = (uint16_t)(((uint16_t)d[6] << 8) | d[7]); }
    if(page == 1u) { m->reasons_low = d[1]; }
    if(page == 1u) { m->effective_current = (int16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 1u) { m->equivalent_current = (int16_t)(((uint16_t)d[4] << 8) | d[5]); }
    if(page == 1u || page == 2u) { m->melt_time = (uint16_t)(((uint16_t)d[6] << 8) | d[7]); }
    if(page == 2u) { m->sequence = d[1]; }
    if(page == 2u) { m->reasons = (uint16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 2u) { m->typical_melt_time = (uint16_t)(((uint16_t)d[4] << 8) | d[5]); }
}

/* 0x6BE, from the AMS, every 200 ms */
#define CAN_ID_LOG_FUSE_LIMIT 0x6BEu
typedef struct
{
    uint8_t horizon;
    bool valid;
    bool authority_valid;
    bool budget_used;
    uint16_t fuse_limit;              /* 0.1 A */
    uint16_t hardware_limit;          /* 0.1 A */
    uint16_t limit_reasons;           /* low bits of AMS_SOP_REASON_* */
} can_log_fuse_limit_t;

static inline void can_log_fuse_limit_pack(const can_log_fuse_limit_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->horizon;
    d[1] = (uint8_t)((m->valid ? 0x01u : 0u) |
                     (m->authority_valid ? 0x02u : 0u) |
                     (m->budget_used ? 0x04u : 0u));
    d[2] = (uint8_t)((uint16_t)m->fuse_limit >> 8);
    d[3] = (uint8_t)m->fuse_limit;
    d[4] = (uint8_t)((uint16_t)m->hardware_limit >> 8);
    d[5] = (uint8_t)m->hardware_limit;
    d[6] = (uint8_t)((uint16_t)m->limit_reasons >> 8);
    d[7] = (uint8_t)m->limit_reasons;
}

static inline void can_log_fuse_limit_unpack(const uint8_t d[8], can_log_fuse_limit_t *m)
{
    m->horizon = d[0];
    m->valid = (d[1] & 0x01u) != 0u;
    m->authority_valid = (d[1] & 0x02u) != 0u;
    m->budget_used = (d[1] & 0x04u) != 0u;
    m->fuse_limit = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->hardware_limit = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->limit_reasons = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x6BF, from the AMS, every 100 ms: pages 128 to 131: first charge estimate of segment 1 to 4, every 1000 ms */
#define CAN_ID_LOG_TUNING 0x6BFu
typedef struct
{
    uint8_t page;
    uint8_t sequence;
    uint8_t segments;
    bool limit_valid;
    bool limit_authority;
    uint32_t estimator_step;
    uint32_t source_time;             /* ms */
    uint16_t measurement_sequence;
    uint8_t start_state;
    uint8_t start_reason;
    uint8_t start_samples;
    uint8_t start_rejects;
    uint16_t start_charge;            /* 0.01 % */
} can_log_tuning_t;

static inline void can_log_tuning_pack(const can_log_tuning_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->page;
    d[1] = (uint8_t)m->sequence;
    d[2] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->segments) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)((uint32_t)m->source_time >> 24)) : 0u) |
                     ((m->page == 128u || m->page == 129u || m->page == 130u || m->page == 131u) ? ((uint8_t)m->start_state) : 0u));
    d[3] = (uint8_t)(((m->page == 0u) ? ((m->limit_valid ? 0x01u : 0u)) : 0u) |
                     ((m->page == 0u) ? ((m->limit_authority ? 0x02u : 0u)) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)((uint32_t)m->source_time >> 16)) : 0u) |
                     ((m->page == 128u || m->page == 129u || m->page == 130u || m->page == 131u) ? ((uint8_t)m->start_reason) : 0u));
    d[4] = (uint8_t)(((m->page == 0u) ? ((uint8_t)((uint32_t)m->estimator_step >> 24)) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)((uint32_t)m->source_time >> 8)) : 0u) |
                     ((m->page == 128u || m->page == 129u || m->page == 130u || m->page == 131u) ? ((uint8_t)m->start_samples) : 0u));
    d[5] = (uint8_t)(((m->page == 0u) ? ((uint8_t)((uint32_t)m->estimator_step >> 16)) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)m->source_time) : 0u) |
                     ((m->page == 128u || m->page == 129u || m->page == 130u || m->page == 131u) ? ((uint8_t)m->start_rejects) : 0u));
    d[6] = (uint8_t)(((m->page == 0u) ? ((uint8_t)((uint32_t)m->estimator_step >> 8)) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)((uint16_t)m->measurement_sequence >> 8)) : 0u) |
                     ((m->page == 128u || m->page == 129u || m->page == 130u || m->page == 131u) ? ((uint8_t)((uint16_t)m->start_charge >> 8)) : 0u));
    d[7] = (uint8_t)(((m->page == 0u) ? ((uint8_t)m->estimator_step) : 0u) |
                     ((m->page == 1u) ? ((uint8_t)m->measurement_sequence) : 0u) |
                     ((m->page == 128u || m->page == 129u || m->page == 130u || m->page == 131u) ? ((uint8_t)m->start_charge) : 0u));
}

static inline void can_log_tuning_unpack(const uint8_t d[8], can_log_tuning_t *m)
{
    const uint32_t page = (d[0] >> 0u) & 255u;
    *m = (can_log_tuning_t){0};
    m->page = d[0];
    m->sequence = d[1];
    if(page == 0u) { m->segments = d[2]; }
    if(page == 0u) { m->limit_valid = (d[3] & 0x01u) != 0u; }
    if(page == 0u) { m->limit_authority = (d[3] & 0x02u) != 0u; }
    if(page == 0u) { m->estimator_step = ((uint32_t)d[4] << 24) | ((uint32_t)d[5] << 16) | ((uint32_t)d[6] << 8) | d[7]; }
    if(page == 1u) { m->source_time = ((uint32_t)d[2] << 24) | ((uint32_t)d[3] << 16) | ((uint32_t)d[4] << 8) | d[5]; }
    if(page == 1u) { m->measurement_sequence = (uint16_t)(((uint16_t)d[6] << 8) | d[7]); }
    if(page == 128u || page == 129u || page == 130u || page == 131u) { m->start_state = d[2]; }
    if(page == 128u || page == 129u || page == 130u || page == 131u) { m->start_reason = d[3]; }
    if(page == 128u || page == 129u || page == 130u || page == 131u) { m->start_samples = d[4]; }
    if(page == 128u || page == 129u || page == 130u || page == 131u) { m->start_rejects = d[5]; }
    if(page == 128u || page == 129u || page == 130u || page == 131u) { m->start_charge = (uint16_t)(((uint16_t)d[6] << 8) | d[7]); }
}

/* 0x6C0, from the AMS, every 200 ms */
#define CAN_ID_LOG_LIMIT_REASONS 0x6C0u
typedef struct
{
    uint8_t horizon;
    uint8_t sequence;
    int16_t charge_power;             /* 0.1 kW */
    uint32_t reasons;                 /* AMS_SOP_REASON_* bits */
} can_log_limit_reasons_t;

static inline void can_log_limit_reasons_pack(const can_log_limit_reasons_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->horizon;
    d[1] = (uint8_t)m->sequence;
    d[2] = (uint8_t)((uint16_t)m->charge_power >> 8);
    d[3] = (uint8_t)m->charge_power;
    d[4] = (uint8_t)((uint32_t)m->reasons >> 24);
    d[5] = (uint8_t)((uint32_t)m->reasons >> 16);
    d[6] = (uint8_t)((uint32_t)m->reasons >> 8);
    d[7] = (uint8_t)m->reasons;
}

static inline void can_log_limit_reasons_unpack(const uint8_t d[8], can_log_limit_reasons_t *m)
{
    m->horizon = d[0];
    m->sequence = d[1];
    m->charge_power = (int16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->reasons = ((uint32_t)d[4] << 24) | ((uint32_t)d[5] << 16) | ((uint32_t)d[6] << 8) | d[7];
}

/* 0x6C1, from the AMS, every 1000 ms: 0xFF where a value is not valid */
#define CAN_ID_LOG_CELL_INFO 0x6C1u
typedef struct
{
    bool resets_valid;                /* for the two counts */
    bool parallel_checked;
    bool parallel_warning;
    bool weakest_valid;
    bool weakest_held;
    uint8_t sequence;
    uint8_t chip_resets;
    uint8_t chain_restarts;
    uint16_t weakest_charge;          /* 0.1 % */
    uint8_t weakest_cell;             /* from 0 */
    uint8_t weakest_segment;          /* from 0 */
    uint8_t suspect_cell;             /* from 0 */
    uint8_t suspect_segment;          /* from 0 */
} can_log_cell_info_t;

static inline void can_log_cell_info_pack(const can_log_cell_info_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((m->resets_valid ? 0x01u : 0u) |
                     (m->parallel_checked ? 0x02u : 0u) |
                     (m->parallel_warning ? 0x04u : 0u) |
                     (m->weakest_valid ? 0x08u : 0u) |
                     (m->weakest_held ? 0x10u : 0u));
    d[1] = (uint8_t)m->sequence;
    d[2] = (uint8_t)m->chip_resets;
    d[3] = (uint8_t)m->chain_restarts;
    d[4] = (uint8_t)((uint16_t)m->weakest_charge >> 8);
    d[5] = (uint8_t)m->weakest_charge;
    d[6] = (uint8_t)(((m->weakest_cell & 0xFu)) |
                     ((m->weakest_segment & 0xFu) << 4));
    d[7] = (uint8_t)(((m->suspect_cell & 0xFu)) |
                     ((m->suspect_segment & 0xFu) << 4));
}

static inline void can_log_cell_info_unpack(const uint8_t d[8], can_log_cell_info_t *m)
{
    m->resets_valid = (d[0] & 0x01u) != 0u;
    m->parallel_checked = (d[0] & 0x02u) != 0u;
    m->parallel_warning = (d[0] & 0x04u) != 0u;
    m->weakest_valid = (d[0] & 0x08u) != 0u;
    m->weakest_held = (d[0] & 0x10u) != 0u;
    m->sequence = d[1];
    m->chip_resets = d[2];
    m->chain_restarts = d[3];
    m->weakest_charge = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->weakest_cell = (d[6]) & 0xFu;
    m->weakest_segment = (d[6] >> 4) & 0xFu;
    m->suspect_cell = (d[7]) & 0xFu;
    m->suspect_segment = (d[7] >> 4) & 0xFu;
}

/* 0x6C2, from the AMS, every 1000 ms: the last cell chip that reset by itself. Also at once after an event */
#define CAN_ID_LOG_CHIP_RESET 0x6C2u
typedef struct
{
    uint8_t sequence;
    uint8_t chips;                    /* one bit for each segment, 0 is none since the start */
    bool full_restart;
    bool bms_ok_dropped;
    bool finished;
    uint16_t duration;                /* ms, 65535 while it runs */
    uint8_t quiet_recoveries;
    uint8_t full_restarts;
} can_log_chip_reset_t;

static inline void can_log_chip_reset_pack(const can_log_chip_reset_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->sequence;
    d[1] = (uint8_t)m->chips;
    d[2] = (uint8_t)((m->full_restart ? 0x01u : 0u) |
                     (m->bms_ok_dropped ? 0x02u : 0u) |
                     (m->finished ? 0x04u : 0u));
    d[3] = (uint8_t)((uint16_t)m->duration >> 8);
    d[4] = (uint8_t)m->duration;
    d[5] = (uint8_t)m->quiet_recoveries;
    d[6] = (uint8_t)m->full_restarts;
    d[7] = 0u;
}

static inline void can_log_chip_reset_unpack(const uint8_t d[8], can_log_chip_reset_t *m)
{
    m->sequence = d[0];
    m->chips = d[1];
    m->full_restart = (d[2] & 0x01u) != 0u;
    m->bms_ok_dropped = (d[2] & 0x02u) != 0u;
    m->finished = (d[2] & 0x04u) != 0u;
    m->duration = (uint16_t)(((uint16_t)d[3] << 8) | d[4]);
    m->quiet_recoveries = d[5];
    m->full_restarts = d[6];
}

/* 0x6C3, from the AMS, every 1000 ms: what blocks BMS_OK and lowers the limit. Also when it changes, at most every 100 ms */
#define CAN_ID_LOG_BLOCKERS 0x6C3u
typedef struct
{
    bool bms_ok;
    bool limit_held;
    bool backup_limit;
    bool test_relaxed;
    uint8_t sequence;
    uint32_t blockers;                /* AMS_BMS_BLOCK_* bits */
    uint8_t limit_reason;             /* 0 not lowered, 1 BMS_OK is off, 0x40 + ams_sop_binding_t, 0x80 + bit of AMS_SOP_REASON_* */
    uint8_t segment;                  /* from 0 */
    uint8_t place;                    /* 0 none, 1 cell, 2 thermistor, 3 chip */
    uint8_t index;                    /* cell or thermistor from 0 */
    uint8_t detail;                   /* reason of the first of voltage, temperature, current that blocks */
} can_log_blockers_t;

static inline void can_log_blockers_pack(const can_log_blockers_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((m->bms_ok ? 0x01u : 0u) |
                     (m->limit_held ? 0x02u : 0u) |
                     (m->backup_limit ? 0x04u : 0u) |
                     (m->test_relaxed ? 0x08u : 0u) |
                     ((m->sequence & 0xFu) << 4));
    d[1] = (uint8_t)(m->blockers >> 16);
    d[2] = (uint8_t)(m->blockers >> 8);
    d[3] = (uint8_t)(m->blockers >> 0);
    d[4] = (uint8_t)m->limit_reason;
    d[5] = (uint8_t)(((m->segment & 0xFu)) |
                     ((m->place & 0xFu) << 4));
    d[6] = (uint8_t)m->index;
    d[7] = (uint8_t)m->detail;
}

static inline void can_log_blockers_unpack(const uint8_t d[8], can_log_blockers_t *m)
{
    m->bms_ok = (d[0] & 0x01u) != 0u;
    m->limit_held = (d[0] & 0x02u) != 0u;
    m->backup_limit = (d[0] & 0x04u) != 0u;
    m->test_relaxed = (d[0] & 0x08u) != 0u;
    m->sequence = (d[0] >> 4) & 0xFu;
    m->blockers = ((uint32_t)d[1] << 16) | ((uint32_t)d[2] << 8) | d[3];
    m->limit_reason = d[4];
    m->segment = (d[5]) & 0xFu;
    m->place = (d[5] >> 4) & 0xFu;
    m->index = d[6];
    m->detail = d[7];
}

/* 0x6C4, from the AMS, every 1000 ms: counts since the last frame */
#define CAN_ID_LOG_NOISE 0x6C4u
typedef struct
{
    uint8_t bus_offs;
    uint8_t sequence;
    uint8_t bad_replies_1;            /* cell chip of segment 1 */
    uint8_t bad_replies_2;
    uint8_t bad_replies_3;
    uint8_t bad_replies_4;
    uint8_t spi_errors;
    uint8_t bad_current;
    uint8_t changed_register;         /* 0 none, else place in ams_reg_table.c from 1 */
    uint8_t brownout_level;           /* 0 not known, 1 off, 2 to 4 level 1 to 3 */
} can_log_noise_t;

static inline void can_log_noise_pack(const can_log_noise_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->bus_offs & 0xFu)) |
                     ((m->sequence & 0xFu) << 4));
    d[1] = (uint8_t)m->bad_replies_1;
    d[2] = (uint8_t)m->bad_replies_2;
    d[3] = (uint8_t)m->bad_replies_3;
    d[4] = (uint8_t)m->bad_replies_4;
    d[5] = (uint8_t)m->spi_errors;
    d[6] = (uint8_t)m->bad_current;
    d[7] = (uint8_t)(((m->changed_register & 0x1Fu)) |
                     ((m->brownout_level & 0x7u) << 5));
}

static inline void can_log_noise_unpack(const uint8_t d[8], can_log_noise_t *m)
{
    m->bus_offs = (d[0]) & 0xFu;
    m->sequence = (d[0] >> 4) & 0xFu;
    m->bad_replies_1 = d[1];
    m->bad_replies_2 = d[2];
    m->bad_replies_3 = d[3];
    m->bad_replies_4 = d[4];
    m->spi_errors = d[5];
    m->bad_current = d[6];
    m->changed_register = (d[7]) & 0x1Fu;
    m->brownout_level = (d[7] >> 5) & 0x7u;
}

/* 0x6C5, from the AMS: the last crash, three times after each start */
#define CAN_ID_LOG_CRASH 0x6C5u
typedef struct
{
    uint8_t part;
    uint8_t copy;
    uint8_t number_low;               /* record number */
    uint8_t kind;                     /* 1 panic, 2 watchdog */
    uint8_t reason;                   /* ams_panic_reason_t or ams_watchdog_block_reason_t */
    uint32_t run;                     /* number of the run that crashed */
    uint16_t stuck_tasks;             /* AMS_HEARTBEAT_* bits */
    uint32_t pc;
    uint16_t reset_cause;             /* top byte of RCC_CSR */
    uint32_t lr;
    uint16_t number_high;             /* record number, bits 8 to 23 */
    uint32_t cfsr;
    uint16_t board;                   /* 1 AMS, 2 ECU */
    uint32_t firmware;                /* CRC of the firmware that crashed */
    uint32_t uptime;                  /* ms */
    uint32_t detail;                  /* assert line, task or fault address */
    uint32_t call_newer;              /* return address, bit 23: code in the RAM at 0 */
    uint32_t call_older;
} can_log_crash_t;

static inline void can_log_crash_pack(const can_log_crash_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->part & 0xFu)) |
                     ((m->copy & 0xFu) << 4));
    d[1] = (uint8_t)m->number_low;
    d[2] = (uint8_t)(((m->part == 0u) ? ((uint8_t)m->kind) : 0u) |
                     ((m->part == 1u) ? ((uint8_t)((uint16_t)m->stuck_tasks >> 8)) : 0u) |
                     ((m->part == 2u) ? ((uint8_t)((uint16_t)m->reset_cause >> 8)) : 0u) |
                     ((m->part == 3u) ? ((uint8_t)((uint16_t)m->number_high >> 8)) : 0u) |
                     ((m->part == 4u) ? ((uint8_t)((uint16_t)m->board >> 8)) : 0u) |
                     ((m->part == 7u || m->part == 8u || m->part == 9u || m->part == 10u || m->part == 11u || m->part == 12u || m->part == 13u) ? ((uint8_t)(m->call_newer >> 16)) : 0u));
    d[3] = (uint8_t)(((m->part == 0u) ? ((uint8_t)m->reason) : 0u) |
                     ((m->part == 1u) ? ((uint8_t)m->stuck_tasks) : 0u) |
                     ((m->part == 2u) ? ((uint8_t)m->reset_cause) : 0u) |
                     ((m->part == 3u) ? ((uint8_t)m->number_high) : 0u) |
                     ((m->part == 4u) ? ((uint8_t)m->board) : 0u) |
                     ((m->part == 7u || m->part == 8u || m->part == 9u || m->part == 10u || m->part == 11u || m->part == 12u || m->part == 13u) ? ((uint8_t)(m->call_newer >> 8)) : 0u));
    d[4] = (uint8_t)(((m->part == 0u) ? ((uint8_t)((uint32_t)m->run >> 24)) : 0u) |
                     ((m->part == 1u) ? ((uint8_t)((uint32_t)m->pc >> 24)) : 0u) |
                     ((m->part == 2u) ? ((uint8_t)((uint32_t)m->lr >> 24)) : 0u) |
                     ((m->part == 3u) ? ((uint8_t)((uint32_t)m->cfsr >> 24)) : 0u) |
                     ((m->part == 4u) ? ((uint8_t)((uint32_t)m->firmware >> 24)) : 0u) |
                     ((m->part == 5u) ? ((uint8_t)((uint32_t)m->uptime >> 24)) : 0u) |
                     ((m->part == 6u) ? ((uint8_t)((uint32_t)m->detail >> 24)) : 0u) |
                     ((m->part == 7u || m->part == 8u || m->part == 9u || m->part == 10u || m->part == 11u || m->part == 12u || m->part == 13u) ? ((uint8_t)(m->call_newer >> 0)) : 0u));
    d[5] = (uint8_t)(((m->part == 0u) ? ((uint8_t)((uint32_t)m->run >> 16)) : 0u) |
                     ((m->part == 1u) ? ((uint8_t)((uint32_t)m->pc >> 16)) : 0u) |
                     ((m->part == 2u) ? ((uint8_t)((uint32_t)m->lr >> 16)) : 0u) |
                     ((m->part == 3u) ? ((uint8_t)((uint32_t)m->cfsr >> 16)) : 0u) |
                     ((m->part == 4u) ? ((uint8_t)((uint32_t)m->firmware >> 16)) : 0u) |
                     ((m->part == 5u) ? ((uint8_t)((uint32_t)m->uptime >> 16)) : 0u) |
                     ((m->part == 6u) ? ((uint8_t)((uint32_t)m->detail >> 16)) : 0u) |
                     ((m->part == 7u || m->part == 8u || m->part == 9u || m->part == 10u || m->part == 11u || m->part == 12u || m->part == 13u) ? ((uint8_t)(m->call_older >> 16)) : 0u));
    d[6] = (uint8_t)(((m->part == 0u) ? ((uint8_t)((uint32_t)m->run >> 8)) : 0u) |
                     ((m->part == 1u) ? ((uint8_t)((uint32_t)m->pc >> 8)) : 0u) |
                     ((m->part == 2u) ? ((uint8_t)((uint32_t)m->lr >> 8)) : 0u) |
                     ((m->part == 3u) ? ((uint8_t)((uint32_t)m->cfsr >> 8)) : 0u) |
                     ((m->part == 4u) ? ((uint8_t)((uint32_t)m->firmware >> 8)) : 0u) |
                     ((m->part == 5u) ? ((uint8_t)((uint32_t)m->uptime >> 8)) : 0u) |
                     ((m->part == 6u) ? ((uint8_t)((uint32_t)m->detail >> 8)) : 0u) |
                     ((m->part == 7u || m->part == 8u || m->part == 9u || m->part == 10u || m->part == 11u || m->part == 12u || m->part == 13u) ? ((uint8_t)(m->call_older >> 8)) : 0u));
    d[7] = (uint8_t)(((m->part == 0u) ? ((uint8_t)m->run) : 0u) |
                     ((m->part == 1u) ? ((uint8_t)m->pc) : 0u) |
                     ((m->part == 2u) ? ((uint8_t)m->lr) : 0u) |
                     ((m->part == 3u) ? ((uint8_t)m->cfsr) : 0u) |
                     ((m->part == 4u) ? ((uint8_t)m->firmware) : 0u) |
                     ((m->part == 5u) ? ((uint8_t)m->uptime) : 0u) |
                     ((m->part == 6u) ? ((uint8_t)m->detail) : 0u) |
                     ((m->part == 7u || m->part == 8u || m->part == 9u || m->part == 10u || m->part == 11u || m->part == 12u || m->part == 13u) ? ((uint8_t)(m->call_older >> 0)) : 0u));
}

static inline void can_log_crash_unpack(const uint8_t d[8], can_log_crash_t *m)
{
    const uint32_t page = (d[0] >> 0u) & 15u;
    *m = (can_log_crash_t){0};
    m->part = (d[0]) & 0xFu;
    m->copy = (d[0] >> 4) & 0xFu;
    m->number_low = d[1];
    if(page == 0u) { m->kind = d[2]; }
    if(page == 0u) { m->reason = d[3]; }
    if(page == 0u) { m->run = ((uint32_t)d[4] << 24) | ((uint32_t)d[5] << 16) | ((uint32_t)d[6] << 8) | d[7]; }
    if(page == 1u) { m->stuck_tasks = (uint16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 1u) { m->pc = ((uint32_t)d[4] << 24) | ((uint32_t)d[5] << 16) | ((uint32_t)d[6] << 8) | d[7]; }
    if(page == 2u) { m->reset_cause = (uint16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 2u) { m->lr = ((uint32_t)d[4] << 24) | ((uint32_t)d[5] << 16) | ((uint32_t)d[6] << 8) | d[7]; }
    if(page == 3u) { m->number_high = (uint16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 3u) { m->cfsr = ((uint32_t)d[4] << 24) | ((uint32_t)d[5] << 16) | ((uint32_t)d[6] << 8) | d[7]; }
    if(page == 4u) { m->board = (uint16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 4u) { m->firmware = ((uint32_t)d[4] << 24) | ((uint32_t)d[5] << 16) | ((uint32_t)d[6] << 8) | d[7]; }
    if(page == 5u) { m->uptime = ((uint32_t)d[4] << 24) | ((uint32_t)d[5] << 16) | ((uint32_t)d[6] << 8) | d[7]; }
    if(page == 6u) { m->detail = ((uint32_t)d[4] << 24) | ((uint32_t)d[5] << 16) | ((uint32_t)d[6] << 8) | d[7]; }
    if(page == 7u || page == 8u || page == 9u || page == 10u || page == 11u || page == 12u || page == 13u) { m->call_newer = ((uint32_t)d[2] << 16) | ((uint32_t)d[3] << 8) | d[4]; }
    if(page == 7u || page == 8u || page == 9u || page == 10u || page == 11u || page == 12u || page == 13u) { m->call_older = ((uint32_t)d[5] << 16) | ((uint32_t)d[6] << 8) | d[7]; }
}

/* 0x6C6, from the AMS, every 200 ms: pages 0 to 3: cell chip of segment 1 to 4, page 4: processor */
#define CAN_ID_LOG_SUPPLY 0x6C6u
typedef struct
{
    uint8_t page;
    uint8_t sequence;
    bool valid;
    bool from_start;                  /* supply and temp were only measured at the start */
    uint8_t reset_reason;             /* chip_reset_t */
    int16_t supply;                   /* mV, analog supply of the cell chip, 3.3 V of the processor */
    int16_t temp;                     /* 0.1 C */
    int16_t digital_supply;           /* mV */
    uint16_t dips;                    /* below about 2.9 V since the start */
} can_log_supply_t;

static inline void can_log_supply_pack(const can_log_supply_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->page & 0xFu)) |
                     ((m->sequence & 0xFu) << 4));
    d[1] = (uint8_t)((m->valid ? 0x01u : 0u) |
                     ((m->page == 4u) ? ((m->from_start ? 0x02u : 0u)) : 0u) |
                     ((m->page == 4u) ? (((m->reset_reason & 0x7u) << 4)) : 0u));
    d[2] = (uint8_t)((uint16_t)m->supply >> 8);
    d[3] = (uint8_t)m->supply;
    d[4] = (uint8_t)((uint16_t)m->temp >> 8);
    d[5] = (uint8_t)m->temp;
    d[6] = (uint8_t)(((m->page == 0u || m->page == 1u || m->page == 2u || m->page == 3u) ? ((uint8_t)((uint16_t)m->digital_supply >> 8)) : 0u) |
                     ((m->page == 4u) ? ((uint8_t)((uint16_t)m->dips >> 8)) : 0u));
    d[7] = (uint8_t)(((m->page == 0u || m->page == 1u || m->page == 2u || m->page == 3u) ? ((uint8_t)m->digital_supply) : 0u) |
                     ((m->page == 4u) ? ((uint8_t)m->dips) : 0u));
}

static inline void can_log_supply_unpack(const uint8_t d[8], can_log_supply_t *m)
{
    const uint32_t page = (d[0] >> 0u) & 15u;
    *m = (can_log_supply_t){0};
    m->page = (d[0]) & 0xFu;
    m->sequence = (d[0] >> 4) & 0xFu;
    m->valid = (d[1] & 0x01u) != 0u;
    if(page == 4u) { m->from_start = (d[1] & 0x02u) != 0u; }
    if(page == 4u) { m->reset_reason = (d[1] >> 4) & 0x7u; }
    m->supply = (int16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->temp = (int16_t)(((uint16_t)d[4] << 8) | d[5]);
    if(page == 0u || page == 1u || page == 2u || page == 3u) { m->digital_supply = (int16_t)(((uint16_t)d[6] << 8) | d[7]); }
    if(page == 4u) { m->dips = (uint16_t)(((uint16_t)d[6] << 8) | d[7]); }
}

/* 0x6C7, from the AMS, every 250 ms: only with AMS_CURRENT_STREAM. Parts 0 to 2: the largest peaks from 100 Hz to 50 kHz, part 3: bands */
#define CAN_ID_LOG_NOISE_SPECTRUM 0x6C7u
typedef struct
{
    uint8_t part;
    uint8_t sequence;
    uint16_t frequency;               /* Hz, 0 is no further peak */
    uint16_t level_50a;               /* 0.1 mV */
    uint16_t level_800a;              /* 0.1 mV */
    uint8_t verdict;                  /* 0 unknown, 1 real current, 2 pickup */
    bool out_of_range_50a;
    bool out_of_range_800a;
    uint8_t to_1khz_50a;              /* 0.01 mV x 10^((value - 1) / 40), 0 is less, also the next five */
    uint8_t to_10khz_50a;
    uint8_t to_50khz_50a;
    uint8_t to_1khz_800a;
    uint8_t to_10khz_800a;
    uint8_t to_50khz_800a;
    uint8_t stream_starts;
} can_log_noise_spectrum_t;

static inline void can_log_noise_spectrum_pack(const can_log_noise_spectrum_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->part & 0x3u)) |
                     ((m->sequence & 0xFu) << 4));
    d[1] = (uint8_t)(((m->part == 0u || m->part == 1u || m->part == 2u) ? ((uint8_t)((uint16_t)m->frequency >> 8)) : 0u) |
                     ((m->part == 3u) ? ((uint8_t)m->to_1khz_50a) : 0u));
    d[2] = (uint8_t)(((m->part == 0u || m->part == 1u || m->part == 2u) ? ((uint8_t)m->frequency) : 0u) |
                     ((m->part == 3u) ? ((uint8_t)m->to_10khz_50a) : 0u));
    d[3] = (uint8_t)(((m->part == 0u || m->part == 1u || m->part == 2u) ? ((uint8_t)((uint16_t)m->level_50a >> 8)) : 0u) |
                     ((m->part == 3u) ? ((uint8_t)m->to_50khz_50a) : 0u));
    d[4] = (uint8_t)(((m->part == 0u || m->part == 1u || m->part == 2u) ? ((uint8_t)m->level_50a) : 0u) |
                     ((m->part == 3u) ? ((uint8_t)m->to_1khz_800a) : 0u));
    d[5] = (uint8_t)(((m->part == 0u || m->part == 1u || m->part == 2u) ? ((uint8_t)((uint16_t)m->level_800a >> 8)) : 0u) |
                     ((m->part == 3u) ? ((uint8_t)m->to_10khz_800a) : 0u));
    d[6] = (uint8_t)(((m->part == 0u || m->part == 1u || m->part == 2u) ? ((uint8_t)m->level_800a) : 0u) |
                     ((m->part == 3u) ? ((uint8_t)m->to_50khz_800a) : 0u));
    d[7] = (uint8_t)(((m->part == 0u || m->part == 1u || m->part == 2u) ? (((m->verdict & 0x3u))) : 0u) |
                     ((m->part == 0u || m->part == 1u || m->part == 2u) ? ((m->out_of_range_50a ? 0x10u : 0u)) : 0u) |
                     ((m->part == 0u || m->part == 1u || m->part == 2u) ? ((m->out_of_range_800a ? 0x20u : 0u)) : 0u) |
                     ((m->part == 3u) ? ((uint8_t)m->stream_starts) : 0u));
}

static inline void can_log_noise_spectrum_unpack(const uint8_t d[8], can_log_noise_spectrum_t *m)
{
    const uint32_t page = (d[0] >> 0u) & 3u;
    *m = (can_log_noise_spectrum_t){0};
    m->part = (d[0]) & 0x3u;
    m->sequence = (d[0] >> 4) & 0xFu;
    if(page == 0u || page == 1u || page == 2u) { m->frequency = (uint16_t)(((uint16_t)d[1] << 8) | d[2]); }
    if(page == 0u || page == 1u || page == 2u) { m->level_50a = (uint16_t)(((uint16_t)d[3] << 8) | d[4]); }
    if(page == 0u || page == 1u || page == 2u) { m->level_800a = (uint16_t)(((uint16_t)d[5] << 8) | d[6]); }
    if(page == 0u || page == 1u || page == 2u) { m->verdict = (d[7]) & 0x3u; }
    if(page == 0u || page == 1u || page == 2u) { m->out_of_range_50a = (d[7] & 0x10u) != 0u; }
    if(page == 0u || page == 1u || page == 2u) { m->out_of_range_800a = (d[7] & 0x20u) != 0u; }
    if(page == 3u) { m->to_1khz_50a = d[1]; }
    if(page == 3u) { m->to_10khz_50a = d[2]; }
    if(page == 3u) { m->to_50khz_50a = d[3]; }
    if(page == 3u) { m->to_1khz_800a = d[4]; }
    if(page == 3u) { m->to_10khz_800a = d[5]; }
    if(page == 3u) { m->to_50khz_800a = d[6]; }
    if(page == 3u) { m->stream_starts = d[7]; }
}

/* 0x6C8, from the AMS, every 100 ms: one task each time */
#define CAN_ID_LOG_TASK 0x6C8u
typedef struct
{
    uint8_t task;                     /* 0 error, 1 current, 2 cell chips, 3 CAN, 4 estimator, 5 fan, 6 IMD, 7 AIR, 8 command line, 9 idle, 10 interrupts */
    bool not_a_number;
    bool divided_by_0;
    bool too_large;
    uint16_t processor_time;          /* 0.1 % */
    uint16_t longest;                 /* 0.01 ms */
    uint16_t stack_free;              /* words */
} can_log_task_t;

static inline void can_log_task_pack(const can_log_task_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->task;
    d[1] = (uint8_t)((m->not_a_number ? 0x01u : 0u) |
                     (m->divided_by_0 ? 0x02u : 0u) |
                     (m->too_large ? 0x04u : 0u));
    d[2] = (uint8_t)((uint16_t)m->processor_time >> 8);
    d[3] = (uint8_t)m->processor_time;
    d[4] = (uint8_t)((uint16_t)m->longest >> 8);
    d[5] = (uint8_t)m->longest;
    d[6] = (uint8_t)((uint16_t)m->stack_free >> 8);
    d[7] = (uint8_t)m->stack_free;
}

static inline void can_log_task_unpack(const uint8_t d[8], can_log_task_t *m)
{
    m->task = d[0];
    m->not_a_number = (d[1] & 0x01u) != 0u;
    m->divided_by_0 = (d[1] & 0x02u) != 0u;
    m->too_large = (d[1] & 0x04u) != 0u;
    m->processor_time = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->longest = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->stack_free = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x6C9, from the AMS, every 1000 ms: since the last frame */
#define CAN_ID_LOG_CAN_ERRORS 0x6C9u
typedef struct
{
    uint8_t sequence;
    uint8_t stuff;
    uint8_t form;
    uint8_t acknowledge;
    uint8_t bit;
    uint8_t crc;
    uint8_t transmit_count;           /* error counter of the chip */
    uint8_t receive_count;            /* error counter of the chip */
} can_log_can_errors_t;

static inline void can_log_can_errors_pack(const can_log_can_errors_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->sequence;
    d[1] = (uint8_t)m->stuff;
    d[2] = (uint8_t)m->form;
    d[3] = (uint8_t)m->acknowledge;
    d[4] = (uint8_t)m->bit;
    d[5] = (uint8_t)m->crc;
    d[6] = (uint8_t)m->transmit_count;
    d[7] = (uint8_t)m->receive_count;
}

static inline void can_log_can_errors_unpack(const uint8_t d[8], can_log_can_errors_t *m)
{
    m->sequence = d[0];
    m->stuff = d[1];
    m->form = d[2];
    m->acknowledge = d[3];
    m->bit = d[4];
    m->crc = d[5];
    m->transmit_count = d[6];
    m->receive_count = d[7];
}

/* 0x6CA, from the AMS, every 100 ms: a page each time. Counts from the start */
#define CAN_ID_LOG_WAITS 0x6CAu
typedef struct
{
    uint8_t about;                    /* 0 task, 1 interrupts, 2 mutex, 3 queue, 4 critical sections */
    uint8_t number;                   /* task as in 0x6C8, mutex or queue */
    uint16_t late;
    uint16_t skipped;                 /* periods */
    uint16_t longest_cycle;           /* 0.01 ms */
    uint16_t processor_time;          /* 0.1 % */
    uint16_t longest;                 /* 0.01 ms */
    uint16_t per_second;
    uint16_t longest_wait;            /* 0.01 ms */
    uint8_t waited;                   /* task, 255 is none */
    uint8_t held;                     /* task, 255 is none */
    uint8_t waits;
    uint8_t time_outs;
    uint16_t most_used;
    uint16_t size;
    uint16_t lost;
    uint16_t longest_off;             /* us */
    uint32_t code;                    /* address of the code that started it */
} can_log_waits_t;

static inline void can_log_waits_pack(const can_log_waits_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->about;
    d[1] = (uint8_t)m->number;
    d[2] = (uint8_t)(((m->about == 0u) ? ((uint8_t)((uint16_t)m->late >> 8)) : 0u) |
                     ((m->about == 1u) ? ((uint8_t)((uint16_t)m->processor_time >> 8)) : 0u) |
                     ((m->about == 2u) ? ((uint8_t)((uint16_t)m->longest_wait >> 8)) : 0u) |
                     ((m->about == 3u) ? ((uint8_t)((uint16_t)m->most_used >> 8)) : 0u) |
                     ((m->about == 4u) ? ((uint8_t)((uint16_t)m->longest_off >> 8)) : 0u));
    d[3] = (uint8_t)(((m->about == 0u) ? ((uint8_t)m->late) : 0u) |
                     ((m->about == 1u) ? ((uint8_t)m->processor_time) : 0u) |
                     ((m->about == 2u) ? ((uint8_t)m->longest_wait) : 0u) |
                     ((m->about == 3u) ? ((uint8_t)m->most_used) : 0u) |
                     ((m->about == 4u) ? ((uint8_t)m->longest_off) : 0u));
    d[4] = (uint8_t)(((m->about == 0u) ? ((uint8_t)((uint16_t)m->skipped >> 8)) : 0u) |
                     ((m->about == 1u) ? ((uint8_t)((uint16_t)m->longest >> 8)) : 0u) |
                     ((m->about == 2u) ? ((uint8_t)m->waited) : 0u) |
                     ((m->about == 3u) ? ((uint8_t)((uint16_t)m->size >> 8)) : 0u) |
                     ((m->about == 4u) ? ((uint8_t)((uint32_t)m->code >> 24)) : 0u));
    d[5] = (uint8_t)(((m->about == 0u) ? ((uint8_t)m->skipped) : 0u) |
                     ((m->about == 1u) ? ((uint8_t)m->longest) : 0u) |
                     ((m->about == 2u) ? ((uint8_t)m->held) : 0u) |
                     ((m->about == 3u) ? ((uint8_t)m->size) : 0u) |
                     ((m->about == 4u) ? ((uint8_t)((uint32_t)m->code >> 16)) : 0u));
    d[6] = (uint8_t)(((m->about == 0u) ? ((uint8_t)((uint16_t)m->longest_cycle >> 8)) : 0u) |
                     ((m->about == 1u) ? ((uint8_t)((uint16_t)m->per_second >> 8)) : 0u) |
                     ((m->about == 2u) ? ((uint8_t)m->waits) : 0u) |
                     ((m->about == 3u) ? ((uint8_t)((uint16_t)m->lost >> 8)) : 0u) |
                     ((m->about == 4u) ? ((uint8_t)((uint32_t)m->code >> 8)) : 0u));
    d[7] = (uint8_t)(((m->about == 0u) ? ((uint8_t)m->longest_cycle) : 0u) |
                     ((m->about == 1u) ? ((uint8_t)m->per_second) : 0u) |
                     ((m->about == 2u) ? ((uint8_t)m->time_outs) : 0u) |
                     ((m->about == 3u) ? ((uint8_t)m->lost) : 0u) |
                     ((m->about == 4u) ? ((uint8_t)m->code) : 0u));
}

static inline void can_log_waits_unpack(const uint8_t d[8], can_log_waits_t *m)
{
    const uint32_t page = (d[0] >> 0u) & 255u;
    *m = (can_log_waits_t){0};
    m->about = d[0];
    m->number = d[1];
    if(page == 0u) { m->late = (uint16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 0u) { m->skipped = (uint16_t)(((uint16_t)d[4] << 8) | d[5]); }
    if(page == 0u) { m->longest_cycle = (uint16_t)(((uint16_t)d[6] << 8) | d[7]); }
    if(page == 1u) { m->processor_time = (uint16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 1u) { m->longest = (uint16_t)(((uint16_t)d[4] << 8) | d[5]); }
    if(page == 1u) { m->per_second = (uint16_t)(((uint16_t)d[6] << 8) | d[7]); }
    if(page == 2u) { m->longest_wait = (uint16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 2u) { m->waited = d[4]; }
    if(page == 2u) { m->held = d[5]; }
    if(page == 2u) { m->waits = d[6]; }
    if(page == 2u) { m->time_outs = d[7]; }
    if(page == 3u) { m->most_used = (uint16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 3u) { m->size = (uint16_t)(((uint16_t)d[4] << 8) | d[5]); }
    if(page == 3u) { m->lost = (uint16_t)(((uint16_t)d[6] << 8) | d[7]); }
    if(page == 4u) { m->longest_off = (uint16_t)(((uint16_t)d[2] << 8) | d[3]); }
    if(page == 4u) { m->code = ((uint32_t)d[4] << 24) | ((uint32_t)d[5] << 16) | ((uint32_t)d[6] << 8) | d[7]; }
}

/* 0x6CB, from the AMS, every 20 ms: only with AMS_CURRENT_STREAM, for 40 s after a fault: the pack current around it */
#define CAN_ID_LOG_FAULT_SNAPSHOT 0x6CBu

/* 0x6CC, from the AMS, every 500 ms: only with AMS_RACE_ENERGY, for Tools/race_budget. Energy since the start of the AMS, at the pack */
#define CAN_ID_LOG_RACE_ENERGY 0x6CCu
typedef struct
{
    uint8_t state;                    /* 0 waiting, 1 counting, 2 stale, 3 broken until the next start */
    uint8_t sequence;                 /* the 0x6CD with the same one is from the same moment */
    uint16_t running;                 /* s, since the first complete reading. A jump is a restart */
    uint32_t discharged;              /* 0.01 Wh */
    uint16_t returned;                /* 0.1 Wh */
} can_log_race_energy_t;

static inline void can_log_race_energy_pack(const can_log_race_energy_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->state & 0xFu)) |
                     ((m->sequence & 0xFu) << 4));
    d[1] = (uint8_t)((uint16_t)m->running >> 8);
    d[2] = (uint8_t)m->running;
    d[3] = (uint8_t)(m->discharged >> 16);
    d[4] = (uint8_t)(m->discharged >> 8);
    d[5] = (uint8_t)(m->discharged >> 0);
    d[6] = (uint8_t)((uint16_t)m->returned >> 8);
    d[7] = (uint8_t)m->returned;
}

static inline void can_log_race_energy_unpack(const uint8_t d[8], can_log_race_energy_t *m)
{
    m->state = (d[0]) & 0xFu;
    m->sequence = (d[0] >> 4) & 0xFu;
    m->running = (uint16_t)(((uint16_t)d[1] << 8) | d[2]);
    m->discharged = ((uint32_t)d[3] << 16) | ((uint32_t)d[4] << 8) | d[5];
    m->returned = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x6CD, from the AMS, every 500 ms: only with AMS_RACE_ENERGY, the charge to 0x6CC */
#define CAN_ID_LOG_RACE_CHARGE 0x6CDu
typedef struct
{
    uint8_t reason;                   /* of broken: 1 BMS_OK was high too early, 2 no good reading for 10 s, 3 other calibration, 4 bad count */
    uint8_t sequence;
    uint8_t estimated;                /* s, time with missing readings, counted too high on purpose */
    uint8_t calibration;              /* low byte of AMS_DHAB_CAL_ID */
    uint32_t discharged;              /* 0.0001 Ah */
    uint16_t returned;                /* 0.001 Ah */
} can_log_race_charge_t;

static inline void can_log_race_charge_pack(const can_log_race_charge_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)(((m->reason & 0xFu)) |
                     ((m->sequence & 0xFu) << 4));
    d[1] = (uint8_t)m->estimated;
    d[2] = (uint8_t)m->calibration;
    d[3] = (uint8_t)(m->discharged >> 16);
    d[4] = (uint8_t)(m->discharged >> 8);
    d[5] = (uint8_t)(m->discharged >> 0);
    d[6] = (uint8_t)((uint16_t)m->returned >> 8);
    d[7] = (uint8_t)m->returned;
}

static inline void can_log_race_charge_unpack(const uint8_t d[8], can_log_race_charge_t *m)
{
    m->reason = (d[0]) & 0xFu;
    m->sequence = (d[0] >> 4) & 0xFu;
    m->estimated = d[1];
    m->calibration = d[2];
    m->discharged = ((uint32_t)d[3] << 16) | ((uint32_t)d[4] << 8) | d[5];
    m->returned = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x6F0, from the ECU: what the ECU received from the AMS */
#define CAN_ID_ECU_FEEDBACK 0x6F0u
typedef struct
{
    uint8_t version;                  /* 1 */
    uint8_t last_sequence;            /* of 0x680 */
    uint8_t last_snapshot;            /* of 0x6AD */
    bool ams_fresh;
    bool authority_valid;
    bool snapshot_complete;
    bool raw_log_overflow;
    bool logger_crashed;
    bool side_task_stopped;
    uint16_t receive_drops;
    uint16_t uptime;
} can_ecu_feedback_t;

static inline void can_ecu_feedback_pack(const can_ecu_feedback_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->version;
    d[1] = (uint8_t)m->last_sequence;
    d[2] = (uint8_t)m->last_snapshot;
    d[3] = (uint8_t)((m->ams_fresh ? 0x01u : 0u) |
                     (m->authority_valid ? 0x02u : 0u) |
                     (m->snapshot_complete ? 0x04u : 0u) |
                     (m->raw_log_overflow ? 0x08u : 0u) |
                     (m->logger_crashed ? 0x10u : 0u) |
                     (m->side_task_stopped ? 0x20u : 0u));
    d[4] = (uint8_t)((uint16_t)m->receive_drops >> 8);
    d[5] = (uint8_t)m->receive_drops;
    d[6] = (uint8_t)((uint16_t)m->uptime >> 8);
    d[7] = (uint8_t)m->uptime;
}

static inline void can_ecu_feedback_unpack(const uint8_t d[8], can_ecu_feedback_t *m)
{
    m->version = d[0];
    m->last_sequence = d[1];
    m->last_snapshot = d[2];
    m->ams_fresh = (d[3] & 0x01u) != 0u;
    m->authority_valid = (d[3] & 0x02u) != 0u;
    m->snapshot_complete = (d[3] & 0x04u) != 0u;
    m->raw_log_overflow = (d[3] & 0x08u) != 0u;
    m->logger_crashed = (d[3] & 0x10u) != 0u;
    m->side_task_stopped = (d[3] & 0x20u) != 0u;
    m->receive_drops = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->uptime = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x700, from the ECU, every 10 ms: raw sensor counts */
#define CAN_ID_ECU_PEDALS 0x700u
typedef struct
{
    uint16_t apps1;
    uint16_t apps2;
    uint16_t brake1;
    uint16_t brake2;
} can_ecu_pedals_t;

static inline void can_ecu_pedals_pack(const can_ecu_pedals_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->apps1 >> 8);
    d[1] = (uint8_t)m->apps1;
    d[2] = (uint8_t)((uint16_t)m->apps2 >> 8);
    d[3] = (uint8_t)m->apps2;
    d[4] = (uint8_t)((uint16_t)m->brake1 >> 8);
    d[5] = (uint8_t)m->brake1;
    d[6] = (uint8_t)((uint16_t)m->brake2 >> 8);
    d[7] = (uint8_t)m->brake2;
}

static inline void can_ecu_pedals_unpack(const uint8_t d[8], can_ecu_pedals_t *m)
{
    m->apps1 = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->apps2 = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->brake1 = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->brake2 = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x701, from the ECU, every 10 ms: torque of the last calculation after each step */
#define CAN_ID_ECU_TORQUE_STEPS 0x701u
typedef struct
{
    int16_t after_pedal;              /* 0.1 Nm */
    int16_t after_inverter;           /* 0.1 Nm */
    int16_t after_ceiling;            /* 0.1 Nm */
    int16_t after_ramp;               /* 0.1 Nm */
} can_ecu_torque_steps_t;

static inline void can_ecu_torque_steps_pack(const can_ecu_torque_steps_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->after_pedal >> 8);
    d[1] = (uint8_t)m->after_pedal;
    d[2] = (uint8_t)((uint16_t)m->after_inverter >> 8);
    d[3] = (uint8_t)m->after_inverter;
    d[4] = (uint8_t)((uint16_t)m->after_ceiling >> 8);
    d[5] = (uint8_t)m->after_ceiling;
    d[6] = (uint8_t)((uint16_t)m->after_ramp >> 8);
    d[7] = (uint8_t)m->after_ramp;
}

static inline void can_ecu_torque_steps_unpack(const uint8_t d[8], can_ecu_torque_steps_t *m)
{
    m->after_pedal = (int16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->after_inverter = (int16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->after_ceiling = (int16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->after_ramp = (int16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x702, from the ECU, every 10 ms: set_by and the lowered bits have the numbers of torque_by_t */
#define CAN_ID_ECU_TORQUE_SENT 0x702u
typedef struct
{
    int16_t after_battery;            /* 0.1 Nm */
    int16_t sent;                     /* 0.1 Nm */
    uint8_t set_by;
    uint8_t clamp_reason;
    uint16_t lowered_by;              /* one bit for each step that lowered it since the last message */
} can_ecu_torque_sent_t;

static inline void can_ecu_torque_sent_pack(const can_ecu_torque_sent_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->after_battery >> 8);
    d[1] = (uint8_t)m->after_battery;
    d[2] = (uint8_t)((uint16_t)m->sent >> 8);
    d[3] = (uint8_t)m->sent;
    d[4] = (uint8_t)m->set_by;
    d[5] = (uint8_t)m->clamp_reason;
    d[6] = (uint8_t)((uint16_t)m->lowered_by >> 8);
    d[7] = (uint8_t)m->lowered_by;
}

static inline void can_ecu_torque_sent_unpack(const uint8_t d[8], can_ecu_torque_sent_t *m)
{
    m->after_battery = (int16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->sent = (int16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->set_by = d[4];
    m->clamp_reason = d[5];
    m->lowered_by = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x703, from the ECU, every 20 ms */
#define CAN_ID_ECU_STATE 0x703u
typedef struct
{
    uint8_t throttle;                 /* % */
    uint8_t brake;                    /* % */
    uint8_t ready_state;              /* 0 waits for high voltage, 1 for the button to be released, 2 for the start conditions, 3 buzzer, 4 ready to drive */
    uint8_t battery_state;            /* ecu_battery_authority_state_t */
    bool firmware_ok;
    bool inverter_enable;
    bool inverter_power;
    bool brake_light;
    bool ready_brake_applied;
    bool lift_pedal;
    bool pedal_unproven;
    bool pedal_warning;
    bool brake_warning;
    bool hv_bms_warning;
    bool ready_button;
    bool tsal;
    bool inverter_ok_pin;
    bool imd_pin_bad;
    bool bms_pin_bad;
    bool bspd_pin_ok;
    bool rearm_required;
    bool torque_valid;
    bool residual_fault;
    bool discharge_limit_valid;
    bool discharge_limit_old;
    bool inverter_latched;
    bool inverter_start_late;
    bool torque_overrun;
    int8_t apps1_percent;             /* % */
    int8_t apps2_percent;             /* % */
} can_ecu_state_t;

static inline void can_ecu_state_pack(const can_ecu_state_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->throttle;
    d[1] = (uint8_t)m->brake;
    d[2] = (uint8_t)(((m->ready_state & 0xFu)) |
                     ((m->battery_state & 0xFu) << 4));
    d[3] = (uint8_t)((m->firmware_ok ? 0x01u : 0u) |
                     (m->inverter_enable ? 0x02u : 0u) |
                     (m->inverter_power ? 0x04u : 0u) |
                     (m->brake_light ? 0x08u : 0u) |
                     (m->ready_brake_applied ? 0x10u : 0u) |
                     (m->lift_pedal ? 0x20u : 0u) |
                     (m->pedal_unproven ? 0x40u : 0u) |
                     (m->pedal_warning ? 0x80u : 0u));
    d[4] = (uint8_t)((m->brake_warning ? 0x01u : 0u) |
                     (m->hv_bms_warning ? 0x02u : 0u) |
                     (m->ready_button ? 0x04u : 0u) |
                     (m->tsal ? 0x08u : 0u) |
                     (m->inverter_ok_pin ? 0x10u : 0u) |
                     (m->imd_pin_bad ? 0x20u : 0u) |
                     (m->bms_pin_bad ? 0x40u : 0u) |
                     (m->bspd_pin_ok ? 0x80u : 0u));
    d[5] = (uint8_t)((m->rearm_required ? 0x01u : 0u) |
                     (m->torque_valid ? 0x02u : 0u) |
                     (m->residual_fault ? 0x04u : 0u) |
                     (m->discharge_limit_valid ? 0x08u : 0u) |
                     (m->discharge_limit_old ? 0x10u : 0u) |
                     (m->inverter_latched ? 0x20u : 0u) |
                     (m->inverter_start_late ? 0x40u : 0u) |
                     (m->torque_overrun ? 0x80u : 0u));
    d[6] = (uint8_t)m->apps1_percent;
    d[7] = (uint8_t)m->apps2_percent;
}

static inline void can_ecu_state_unpack(const uint8_t d[8], can_ecu_state_t *m)
{
    m->throttle = d[0];
    m->brake = d[1];
    m->ready_state = (d[2]) & 0xFu;
    m->battery_state = (d[2] >> 4) & 0xFu;
    m->firmware_ok = (d[3] & 0x01u) != 0u;
    m->inverter_enable = (d[3] & 0x02u) != 0u;
    m->inverter_power = (d[3] & 0x04u) != 0u;
    m->brake_light = (d[3] & 0x08u) != 0u;
    m->ready_brake_applied = (d[3] & 0x10u) != 0u;
    m->lift_pedal = (d[3] & 0x20u) != 0u;
    m->pedal_unproven = (d[3] & 0x40u) != 0u;
    m->pedal_warning = (d[3] & 0x80u) != 0u;
    m->brake_warning = (d[4] & 0x01u) != 0u;
    m->hv_bms_warning = (d[4] & 0x02u) != 0u;
    m->ready_button = (d[4] & 0x04u) != 0u;
    m->tsal = (d[4] & 0x08u) != 0u;
    m->inverter_ok_pin = (d[4] & 0x10u) != 0u;
    m->imd_pin_bad = (d[4] & 0x20u) != 0u;
    m->bms_pin_bad = (d[4] & 0x40u) != 0u;
    m->bspd_pin_ok = (d[4] & 0x80u) != 0u;
    m->rearm_required = (d[5] & 0x01u) != 0u;
    m->torque_valid = (d[5] & 0x02u) != 0u;
    m->residual_fault = (d[5] & 0x04u) != 0u;
    m->discharge_limit_valid = (d[5] & 0x08u) != 0u;
    m->discharge_limit_old = (d[5] & 0x10u) != 0u;
    m->inverter_latched = (d[5] & 0x20u) != 0u;
    m->inverter_start_late = (d[5] & 0x40u) != 0u;
    m->torque_overrun = (d[5] & 0x80u) != 0u;
    m->apps1_percent = (int8_t)d[6];
    m->apps2_percent = (int8_t)d[7];
}

/* 0x704, from the ECU, every 20 ms: each bit: the fault was there since the last message. What each does is in ecu_fault_table.h */
#define CAN_ID_ECU_FAULTS 0x704u
typedef struct
{
    bool hard_fault;
    bool imd;
    bool bms;
    bool bspd;
    bool cm200_fault;
    bool cm200_not_ready;
    bool ams_health;
    bool ams_no_torque;
    bool can;
    bool can_rx;
    bool can_tx;
    bool can_hardware;
    bool pedal;
    bool brake;
    bool brake_and_pedal;
    bool pack_current;
    bool coolant;
    bool torque_late;
    bool task_stuck;
    bool startup;
    bool can_not_started;
    bool cm200_fault_pin;
    bool cli;
    bool accelerometer;
    bool dashboard;
    uint8_t side_tasks_stopped;       /* one bit each: CLI, accelerometer, dashboard, logger */
    int8_t brake1_percent;            /* % */
    int8_t brake2_percent;            /* % */
    uint8_t rolling_counter;
} can_ecu_faults_t;

static inline void can_ecu_faults_pack(const can_ecu_faults_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((m->hard_fault ? 0x01u : 0u) |
                     (m->imd ? 0x02u : 0u) |
                     (m->bms ? 0x04u : 0u) |
                     (m->bspd ? 0x08u : 0u) |
                     (m->cm200_fault ? 0x10u : 0u) |
                     (m->cm200_not_ready ? 0x20u : 0u) |
                     (m->ams_health ? 0x40u : 0u) |
                     (m->ams_no_torque ? 0x80u : 0u));
    d[1] = (uint8_t)((m->can ? 0x01u : 0u) |
                     (m->can_rx ? 0x02u : 0u) |
                     (m->can_tx ? 0x04u : 0u) |
                     (m->can_hardware ? 0x08u : 0u) |
                     (m->pedal ? 0x10u : 0u) |
                     (m->brake ? 0x20u : 0u) |
                     (m->brake_and_pedal ? 0x40u : 0u) |
                     (m->pack_current ? 0x80u : 0u));
    d[2] = (uint8_t)((m->coolant ? 0x01u : 0u) |
                     (m->torque_late ? 0x02u : 0u) |
                     (m->task_stuck ? 0x04u : 0u) |
                     (m->startup ? 0x08u : 0u) |
                     (m->can_not_started ? 0x10u : 0u) |
                     (m->cm200_fault_pin ? 0x20u : 0u) |
                     (m->cli ? 0x40u : 0u) |
                     (m->accelerometer ? 0x80u : 0u));
    d[3] = (uint8_t)((m->dashboard ? 0x01u : 0u));
    d[4] = (uint8_t)m->side_tasks_stopped;
    d[5] = (uint8_t)m->brake1_percent;
    d[6] = (uint8_t)m->brake2_percent;
    d[7] = (uint8_t)m->rolling_counter;
}

static inline void can_ecu_faults_unpack(const uint8_t d[8], can_ecu_faults_t *m)
{
    m->hard_fault = (d[0] & 0x01u) != 0u;
    m->imd = (d[0] & 0x02u) != 0u;
    m->bms = (d[0] & 0x04u) != 0u;
    m->bspd = (d[0] & 0x08u) != 0u;
    m->cm200_fault = (d[0] & 0x10u) != 0u;
    m->cm200_not_ready = (d[0] & 0x20u) != 0u;
    m->ams_health = (d[0] & 0x40u) != 0u;
    m->ams_no_torque = (d[0] & 0x80u) != 0u;
    m->can = (d[1] & 0x01u) != 0u;
    m->can_rx = (d[1] & 0x02u) != 0u;
    m->can_tx = (d[1] & 0x04u) != 0u;
    m->can_hardware = (d[1] & 0x08u) != 0u;
    m->pedal = (d[1] & 0x10u) != 0u;
    m->brake = (d[1] & 0x20u) != 0u;
    m->brake_and_pedal = (d[1] & 0x40u) != 0u;
    m->pack_current = (d[1] & 0x80u) != 0u;
    m->coolant = (d[2] & 0x01u) != 0u;
    m->torque_late = (d[2] & 0x02u) != 0u;
    m->task_stuck = (d[2] & 0x04u) != 0u;
    m->startup = (d[2] & 0x08u) != 0u;
    m->can_not_started = (d[2] & 0x10u) != 0u;
    m->cm200_fault_pin = (d[2] & 0x20u) != 0u;
    m->cli = (d[2] & 0x40u) != 0u;
    m->accelerometer = (d[2] & 0x80u) != 0u;
    m->dashboard = (d[3] & 0x01u) != 0u;
    m->side_tasks_stopped = d[4];
    m->brake1_percent = (int8_t)d[5];
    m->brake2_percent = (int8_t)d[6];
    m->rolling_counter = d[7];
}

/* 0x705, from the ECU, every 20 ms: the measured-current limiter */
#define CAN_ID_ECU_LIMITER 0x705u
typedef struct
{
    int16_t torque_limit;             /* 0.1 Nm */
    uint16_t current_target;          /* 0.1 A */
    uint16_t gain;                    /* 0.001 */
    uint8_t over_limit;               /* 2 ms */
    uint8_t fault_reason;
    bool fault;
    bool data_lost;
    bool fast_current;
} can_ecu_limiter_t;

static inline void can_ecu_limiter_pack(const can_ecu_limiter_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->torque_limit >> 8);
    d[1] = (uint8_t)m->torque_limit;
    d[2] = (uint8_t)((uint16_t)m->current_target >> 8);
    d[3] = (uint8_t)m->current_target;
    d[4] = (uint8_t)((uint16_t)m->gain >> 8);
    d[5] = (uint8_t)m->gain;
    d[6] = (uint8_t)m->over_limit;
    d[7] = (uint8_t)(((m->fault_reason & 0xFu)) |
                     (m->fault ? 0x10u : 0u) |
                     (m->data_lost ? 0x20u : 0u) |
                     (m->fast_current ? 0x40u : 0u));
}

static inline void can_ecu_limiter_unpack(const uint8_t d[8], can_ecu_limiter_t *m)
{
    m->torque_limit = (int16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->current_target = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->gain = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->over_limit = d[6];
    m->fault_reason = (d[7]) & 0xFu;
    m->fault = (d[7] & 0x10u) != 0u;
    m->data_lost = (d[7] & 0x20u) != 0u;
    m->fast_current = (d[7] & 0x40u) != 0u;
}

/* 0x706, from the ECU, every 200 ms */
#define CAN_ID_ECU_ACCELERATION 0x706u
typedef struct
{
    int16_t x;                        /* 0.001 g */
    int16_t y;                        /* 0.001 g */
    int16_t z;                        /* 0.001 g */
    int16_t temperature;              /* 0.1 C */
} can_ecu_acceleration_t;

static inline void can_ecu_acceleration_pack(const can_ecu_acceleration_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->x >> 8);
    d[1] = (uint8_t)m->x;
    d[2] = (uint8_t)((uint16_t)m->y >> 8);
    d[3] = (uint8_t)m->y;
    d[4] = (uint8_t)((uint16_t)m->z >> 8);
    d[5] = (uint8_t)m->z;
    d[6] = (uint8_t)((uint16_t)m->temperature >> 8);
    d[7] = (uint8_t)m->temperature;
}

static inline void can_ecu_acceleration_unpack(const uint8_t d[8], can_ecu_acceleration_t *m)
{
    m->x = (int16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->y = (int16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->z = (int16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->temperature = (int16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x707, from the ECU, every 200 ms */
#define CAN_ID_ECU_ROTATION 0x707u
typedef struct
{
    int16_t x;                        /* 0.1 deg/s */
    int16_t y;                        /* 0.1 deg/s */
    int16_t z;                        /* 0.1 deg/s */
    uint16_t bus_freed;               /* times the sensor bus had to be freed */
} can_ecu_rotation_t;

static inline void can_ecu_rotation_pack(const can_ecu_rotation_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->x >> 8);
    d[1] = (uint8_t)m->x;
    d[2] = (uint8_t)((uint16_t)m->y >> 8);
    d[3] = (uint8_t)m->y;
    d[4] = (uint8_t)((uint16_t)m->z >> 8);
    d[5] = (uint8_t)m->z;
    d[6] = (uint8_t)((uint16_t)m->bus_freed >> 8);
    d[7] = (uint8_t)m->bus_freed;
}

static inline void can_ecu_rotation_unpack(const uint8_t d[8], can_ecu_rotation_t *m)
{
    m->x = (int16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->y = (int16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->z = (int16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->bus_freed = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x708, from the ECU, every 200 ms: -32768: not known */
#define CAN_ID_ECU_COOLANT 0x708u
typedef struct
{
    int16_t pressure;                 /* 0.01 psi */
    int16_t flow;                     /* 0.01 l/min */
    int16_t temp_in;                  /* 0.1 C */
    int16_t temp_out;                 /* 0.1 C */
} can_ecu_coolant_t;

static inline void can_ecu_coolant_pack(const can_ecu_coolant_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->pressure >> 8);
    d[1] = (uint8_t)m->pressure;
    d[2] = (uint8_t)((uint16_t)m->flow >> 8);
    d[3] = (uint8_t)m->flow;
    d[4] = (uint8_t)((uint16_t)m->temp_in >> 8);
    d[5] = (uint8_t)m->temp_in;
    d[6] = (uint8_t)((uint16_t)m->temp_out >> 8);
    d[7] = (uint8_t)m->temp_out;
}

static inline void can_ecu_coolant_unpack(const uint8_t d[8], can_ecu_coolant_t *m)
{
    m->pressure = (int16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->flow = (int16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->temp_in = (int16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->temp_out = (int16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x709, from the ECU, every 200 ms */
#define CAN_ID_ECU_PUMP 0x709u
typedef struct
{
    uint16_t command;                 /* 0.1 % */
    uint8_t s_duty;                   /* % */
    uint8_t gate_duty;                /* % */
    uint16_t fault_flags;
    uint8_t pump_flags;
    uint8_t mode;                     /* 0 automatic, 1 full speed after a fault, 2 by hand */
    bool sensors_valid;
} can_ecu_pump_t;

static inline void can_ecu_pump_pack(const can_ecu_pump_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->command >> 8);
    d[1] = (uint8_t)m->command;
    d[2] = (uint8_t)m->s_duty;
    d[3] = (uint8_t)m->gate_duty;
    d[4] = (uint8_t)((uint16_t)m->fault_flags >> 8);
    d[5] = (uint8_t)m->fault_flags;
    d[6] = (uint8_t)m->pump_flags;
    d[7] = (uint8_t)(((m->mode & 0xFu)) |
                     (m->sensors_valid ? 0x10u : 0u));
}

static inline void can_ecu_pump_unpack(const uint8_t d[8], can_ecu_pump_t *m)
{
    m->command = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->s_duty = d[2];
    m->gate_duty = d[3];
    m->fault_flags = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->pump_flags = d[6];
    m->mode = (d[7]) & 0xFu;
    m->sensors_valid = (d[7] & 0x10u) != 0u;
}

/* 0x70A, from the ECU, every 100 ms: 65535: that or longer */
#define CAN_ID_ECU_TIMING 0x70Au
typedef struct
{
    uint16_t torque_last;             /* us */
    uint16_t torque_longest;          /* us */
    uint16_t last_check_last;         /* us */
    uint16_t last_check_longest;      /* us */
} can_ecu_timing_t;

static inline void can_ecu_timing_pack(const can_ecu_timing_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->torque_last >> 8);
    d[1] = (uint8_t)m->torque_last;
    d[2] = (uint8_t)((uint16_t)m->torque_longest >> 8);
    d[3] = (uint8_t)m->torque_longest;
    d[4] = (uint8_t)((uint16_t)m->last_check_last >> 8);
    d[5] = (uint8_t)m->last_check_last;
    d[6] = (uint8_t)((uint16_t)m->last_check_longest >> 8);
    d[7] = (uint8_t)m->last_check_longest;
}

static inline void can_ecu_timing_unpack(const uint8_t d[8], can_ecu_timing_t *m)
{
    m->torque_last = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->torque_longest = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->last_check_last = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->last_check_longest = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x70B, from the ECU, every 100 ms: 65535: that or longer, or never */
#define CAN_ID_ECU_AGES 0x70Bu
typedef struct
{
    uint16_t ams_limit;               /* ms */
    uint16_t ams_status;              /* ms */
    uint16_t inverter_state;          /* ms */
    uint16_t inverter_torque;         /* ms */
} can_ecu_ages_t;

static inline void can_ecu_ages_pack(const can_ecu_ages_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->ams_limit >> 8);
    d[1] = (uint8_t)m->ams_limit;
    d[2] = (uint8_t)((uint16_t)m->ams_status >> 8);
    d[3] = (uint8_t)m->ams_status;
    d[4] = (uint8_t)((uint16_t)m->inverter_state >> 8);
    d[5] = (uint8_t)m->inverter_state;
    d[6] = (uint8_t)((uint16_t)m->inverter_torque >> 8);
    d[7] = (uint8_t)m->inverter_torque;
}

static inline void can_ecu_ages_unpack(const uint8_t d[8], can_ecu_ages_t *m)
{
    m->ams_limit = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->ams_status = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->inverter_state = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->inverter_torque = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x70C, from the ECU, every 100 ms */
#define CAN_ID_ECU_INVERTER_CHECK 0x70Cu
typedef struct
{
    uint16_t echo_mismatches;
    uint16_t restarts;
    int16_t voltage_difference;       /* 0.1 V, inverter minus AMS */
    bool voltage_compared;
    bool voltage_mismatch;
    bool echo_warning;
    bool counter_warning;
    bool timer_warning;
    bool echo_fault;
    bool counter_fault;
    bool timer_reset_fault;
    uint8_t frames_bad;               /* wraps */
} can_ecu_inverter_check_t;

static inline void can_ecu_inverter_check_pack(const can_ecu_inverter_check_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->echo_mismatches >> 8);
    d[1] = (uint8_t)m->echo_mismatches;
    d[2] = (uint8_t)((uint16_t)m->restarts >> 8);
    d[3] = (uint8_t)m->restarts;
    d[4] = (uint8_t)((uint16_t)m->voltage_difference >> 8);
    d[5] = (uint8_t)m->voltage_difference;
    d[6] = (uint8_t)((m->voltage_compared ? 0x01u : 0u) |
                     (m->voltage_mismatch ? 0x02u : 0u) |
                     (m->echo_warning ? 0x04u : 0u) |
                     (m->counter_warning ? 0x08u : 0u) |
                     (m->timer_warning ? 0x10u : 0u) |
                     (m->echo_fault ? 0x20u : 0u) |
                     (m->counter_fault ? 0x40u : 0u) |
                     (m->timer_reset_fault ? 0x80u : 0u));
    d[7] = (uint8_t)m->frames_bad;
}

static inline void can_ecu_inverter_check_unpack(const uint8_t d[8], can_ecu_inverter_check_t *m)
{
    m->echo_mismatches = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->restarts = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->voltage_difference = (int16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->voltage_compared = (d[6] & 0x01u) != 0u;
    m->voltage_mismatch = (d[6] & 0x02u) != 0u;
    m->echo_warning = (d[6] & 0x04u) != 0u;
    m->counter_warning = (d[6] & 0x08u) != 0u;
    m->timer_warning = (d[6] & 0x10u) != 0u;
    m->echo_fault = (d[6] & 0x20u) != 0u;
    m->counter_fault = (d[6] & 0x40u) != 0u;
    m->timer_reset_fault = (d[6] & 0x80u) != 0u;
    m->frames_bad = d[7];
}

/* 0x70D, from the ECU, every 100 ms: 0 in builds that measure the current instead */
#define CAN_ID_ECU_CURRENT_MODEL 0x70Du
typedef struct
{
    int16_t lowest;                   /* 0.1 A */
    int16_t highest;                  /* 0.1 A */
    uint16_t violations;
    uint8_t steady_steps;
    uint8_t change_steps;
} can_ecu_current_model_t;

static inline void can_ecu_current_model_pack(const can_ecu_current_model_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->lowest >> 8);
    d[1] = (uint8_t)m->lowest;
    d[2] = (uint8_t)((uint16_t)m->highest >> 8);
    d[3] = (uint8_t)m->highest;
    d[4] = (uint8_t)((uint16_t)m->violations >> 8);
    d[5] = (uint8_t)m->violations;
    d[6] = (uint8_t)m->steady_steps;
    d[7] = (uint8_t)m->change_steps;
}

static inline void can_ecu_current_model_unpack(const uint8_t d[8], can_ecu_current_model_t *m)
{
    m->lowest = (int16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->highest = (int16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->violations = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->steady_steps = d[6];
    m->change_steps = d[7];
}

/* 0x70E, from the ECU: when it happens. A row of the ECU's event file */
#define CAN_ID_ECU_EVENT 0x70Eu
typedef struct
{
    uint8_t number;                   /* ecu_event_id_t */
    uint8_t edge;                     /* ecu_event_edge_t */
    uint16_t duration;                /* ms, 65535: that or longer */
    int32_t value;
} can_ecu_event_t;

static inline void can_ecu_event_pack(const can_ecu_event_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->number;
    d[1] = (uint8_t)m->edge;
    d[2] = (uint8_t)((uint16_t)m->duration >> 8);
    d[3] = (uint8_t)m->duration;
    d[4] = (uint8_t)((uint32_t)m->value >> 24);
    d[5] = (uint8_t)((uint32_t)m->value >> 16);
    d[6] = (uint8_t)((uint32_t)m->value >> 8);
    d[7] = (uint8_t)m->value;
}

static inline void can_ecu_event_unpack(const uint8_t d[8], can_ecu_event_t *m)
{
    m->number = d[0];
    m->edge = d[1];
    m->duration = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->value = (int32_t)(((uint32_t)d[4] << 24) | ((uint32_t)d[5] << 16) | ((uint32_t)d[6] << 8) | d[7]);
}

/* 0x70F, from the ECU: when a setup register of the chip changed */
#define CAN_ID_ECU_REGISTER 0x70Fu
typedef struct
{
    uint8_t number;
    uint32_t value;
} can_ecu_register_t;

static inline void can_ecu_register_pack(const can_ecu_register_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)m->number;
    d[1] = 0u;
    d[2] = 0u;
    d[3] = 0u;
    d[4] = (uint8_t)((uint32_t)m->value >> 24);
    d[5] = (uint8_t)((uint32_t)m->value >> 16);
    d[6] = (uint8_t)((uint32_t)m->value >> 8);
    d[7] = (uint8_t)m->value;
}

static inline void can_ecu_register_unpack(const uint8_t d[8], can_ecu_register_t *m)
{
    m->number = d[0];
    m->value = ((uint32_t)d[4] << 24) | ((uint32_t)d[5] << 16) | ((uint32_t)d[6] << 8) | d[7];
}

/* 0x710, from the ECU, every 1000 ms: wrap */
#define CAN_ID_ECU_CAN_RECEIVED 0x710u
typedef struct
{
    uint32_t used;
    uint32_t ignored;
} can_ecu_can_received_t;

static inline void can_ecu_can_received_pack(const can_ecu_can_received_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint32_t)m->used >> 24);
    d[1] = (uint8_t)((uint32_t)m->used >> 16);
    d[2] = (uint8_t)((uint32_t)m->used >> 8);
    d[3] = (uint8_t)m->used;
    d[4] = (uint8_t)((uint32_t)m->ignored >> 24);
    d[5] = (uint8_t)((uint32_t)m->ignored >> 16);
    d[6] = (uint8_t)((uint32_t)m->ignored >> 8);
    d[7] = (uint8_t)m->ignored;
}

static inline void can_ecu_can_received_unpack(const uint8_t d[8], can_ecu_can_received_t *m)
{
    m->used = ((uint32_t)d[0] << 24) | ((uint32_t)d[1] << 16) | ((uint32_t)d[2] << 8) | d[3];
    m->ignored = ((uint32_t)d[4] << 24) | ((uint32_t)d[5] << 16) | ((uint32_t)d[6] << 8) | d[7];
}

/* 0x711, from the ECU, every 1000 ms: wrap */
#define CAN_ID_ECU_CAN_RECEIVE_ERRORS 0x711u
typedef struct
{
    uint16_t malformed;
    uint16_t remote;
    uint16_t overruns;
    uint16_t overruns_detail;
} can_ecu_can_receive_errors_t;

static inline void can_ecu_can_receive_errors_pack(const can_ecu_can_receive_errors_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->malformed >> 8);
    d[1] = (uint8_t)m->malformed;
    d[2] = (uint8_t)((uint16_t)m->remote >> 8);
    d[3] = (uint8_t)m->remote;
    d[4] = (uint8_t)((uint16_t)m->overruns >> 8);
    d[5] = (uint8_t)m->overruns;
    d[6] = (uint8_t)((uint16_t)m->overruns_detail >> 8);
    d[7] = (uint8_t)m->overruns_detail;
}

static inline void can_ecu_can_receive_errors_unpack(const uint8_t d[8], can_ecu_can_receive_errors_t *m)
{
    m->malformed = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->remote = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->overruns = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->overruns_detail = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x712, from the ECU, every 1000 ms: torque messages. Wrap */
#define CAN_ID_ECU_CAN_TORQUE 0x712u
typedef struct
{
    uint16_t sent;
    uint16_t lost;
    uint16_t resent;
    uint16_t rejected;
} can_ecu_can_torque_t;

static inline void can_ecu_can_torque_pack(const can_ecu_can_torque_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->sent >> 8);
    d[1] = (uint8_t)m->sent;
    d[2] = (uint8_t)((uint16_t)m->lost >> 8);
    d[3] = (uint8_t)m->lost;
    d[4] = (uint8_t)((uint16_t)m->resent >> 8);
    d[5] = (uint8_t)m->resent;
    d[6] = (uint8_t)((uint16_t)m->rejected >> 8);
    d[7] = (uint8_t)m->rejected;
}

static inline void can_ecu_can_torque_unpack(const uint8_t d[8], can_ecu_can_torque_t *m)
{
    m->sent = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->lost = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->resent = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->rejected = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x713, from the ECU, every 1000 ms */
#define CAN_ID_ECU_CAN_WAIT 0x713u
typedef struct
{
    uint16_t wait_longest;            /* us */
    uint16_t wait_timeouts;
    uint16_t complete_timeouts;
    uint8_t last_rejection_reason;
    uint8_t late_calculations;        /* wraps */
} can_ecu_can_wait_t;

static inline void can_ecu_can_wait_pack(const can_ecu_can_wait_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->wait_longest >> 8);
    d[1] = (uint8_t)m->wait_longest;
    d[2] = (uint8_t)((uint16_t)m->wait_timeouts >> 8);
    d[3] = (uint8_t)m->wait_timeouts;
    d[4] = (uint8_t)((uint16_t)m->complete_timeouts >> 8);
    d[5] = (uint8_t)m->complete_timeouts;
    d[6] = (uint8_t)m->last_rejection_reason;
    d[7] = (uint8_t)m->late_calculations;
}

static inline void can_ecu_can_wait_unpack(const uint8_t d[8], can_ecu_can_wait_t *m)
{
    m->wait_longest = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->wait_timeouts = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->complete_timeouts = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->last_rejection_reason = d[6];
    m->late_calculations = d[7];
}

/* 0x714, from the ECU, every 1000 ms: messages after the torque message. Wrap */
#define CAN_ID_ECU_CAN_OTHER 0x714u
typedef struct
{
    uint32_t sent;                    /* this logger data */
    uint16_t lost;
    uint16_t dropped;
} can_ecu_can_other_t;

static inline void can_ecu_can_other_pack(const can_ecu_can_other_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint32_t)m->sent >> 24);
    d[1] = (uint8_t)((uint32_t)m->sent >> 16);
    d[2] = (uint8_t)((uint32_t)m->sent >> 8);
    d[3] = (uint8_t)m->sent;
    d[4] = (uint8_t)((uint16_t)m->lost >> 8);
    d[5] = (uint8_t)m->lost;
    d[6] = (uint8_t)((uint16_t)m->dropped >> 8);
    d[7] = (uint8_t)m->dropped;
}

static inline void can_ecu_can_other_unpack(const uint8_t d[8], can_ecu_can_other_t *m)
{
    m->sent = ((uint32_t)d[0] << 24) | ((uint32_t)d[1] << 16) | ((uint32_t)d[2] << 8) | d[3];
    m->lost = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->dropped = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x715, from the ECU, every 1000 ms: wrap */
#define CAN_ID_ECU_CAN_HEALTH 0x715u
typedef struct
{
    uint16_t soft_errors;
    uint16_t recoveries;
    uint16_t restarts;
    uint16_t receive_recoveries;
} can_ecu_can_health_t;

static inline void can_ecu_can_health_pack(const can_ecu_can_health_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->soft_errors >> 8);
    d[1] = (uint8_t)m->soft_errors;
    d[2] = (uint8_t)((uint16_t)m->recoveries >> 8);
    d[3] = (uint8_t)m->recoveries;
    d[4] = (uint8_t)((uint16_t)m->restarts >> 8);
    d[5] = (uint8_t)m->restarts;
    d[6] = (uint8_t)((uint16_t)m->receive_recoveries >> 8);
    d[7] = (uint8_t)m->receive_recoveries;
}

static inline void can_ecu_can_health_unpack(const uint8_t d[8], can_ecu_can_health_t *m)
{
    m->soft_errors = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->recoveries = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->restarts = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->receive_recoveries = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x716, from the ECU, every 1000 ms: 0x6F0. Wrap */
#define CAN_ID_ECU_CAN_FEEDBACK 0x716u
typedef struct
{
    uint16_t sent;
    uint16_t lost;
    uint16_t deferred;
    uint16_t failed;
} can_ecu_can_feedback_t;

static inline void can_ecu_can_feedback_pack(const can_ecu_can_feedback_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->sent >> 8);
    d[1] = (uint8_t)m->sent;
    d[2] = (uint8_t)((uint16_t)m->lost >> 8);
    d[3] = (uint8_t)m->lost;
    d[4] = (uint8_t)((uint16_t)m->deferred >> 8);
    d[5] = (uint8_t)m->deferred;
    d[6] = (uint8_t)((uint16_t)m->failed >> 8);
    d[7] = (uint8_t)m->failed;
}

static inline void can_ecu_can_feedback_unpack(const uint8_t d[8], can_ecu_can_feedback_t *m)
{
    m->sent = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->lost = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->deferred = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->failed = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x717, from the ECU, every 1000 ms */
#define CAN_ID_ECU_CAN_ERROR 0x717u
typedef struct
{
    uint32_t last_error;              /* HAL_CAN_ERROR bits */
    uint16_t receive_interrupt_longest;/* us */
    uint16_t receive_interrupt_full;  /* wraps */
} can_ecu_can_error_t;

static inline void can_ecu_can_error_pack(const can_ecu_can_error_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint32_t)m->last_error >> 24);
    d[1] = (uint8_t)((uint32_t)m->last_error >> 16);
    d[2] = (uint8_t)((uint32_t)m->last_error >> 8);
    d[3] = (uint8_t)m->last_error;
    d[4] = (uint8_t)((uint16_t)m->receive_interrupt_longest >> 8);
    d[5] = (uint8_t)m->receive_interrupt_longest;
    d[6] = (uint8_t)((uint16_t)m->receive_interrupt_full >> 8);
    d[7] = (uint8_t)m->receive_interrupt_full;
}

static inline void can_ecu_can_error_unpack(const uint8_t d[8], can_ecu_can_error_t *m)
{
    m->last_error = ((uint32_t)d[0] << 24) | ((uint32_t)d[1] << 16) | ((uint32_t)d[2] << 8) | d[3];
    m->receive_interrupt_longest = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->receive_interrupt_full = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x718, from the ECU, every 1000 ms: lowest and highest counts since the start */
#define CAN_ID_ECU_PEDAL_RANGE 0x718u
typedef struct
{
    uint16_t apps1_low;
    uint16_t apps1_high;
    uint16_t apps2_low;
    uint16_t apps2_high;
} can_ecu_pedal_range_t;

static inline void can_ecu_pedal_range_pack(const can_ecu_pedal_range_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->apps1_low >> 8);
    d[1] = (uint8_t)m->apps1_low;
    d[2] = (uint8_t)((uint16_t)m->apps1_high >> 8);
    d[3] = (uint8_t)m->apps1_high;
    d[4] = (uint8_t)((uint16_t)m->apps2_low >> 8);
    d[5] = (uint8_t)m->apps2_low;
    d[6] = (uint8_t)((uint16_t)m->apps2_high >> 8);
    d[7] = (uint8_t)m->apps2_high;
}

static inline void can_ecu_pedal_range_unpack(const uint8_t d[8], can_ecu_pedal_range_t *m)
{
    m->apps1_low = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->apps1_high = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->apps2_low = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->apps2_high = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x719, from the ECU, every 1000 ms: lowest and highest counts since the start */
#define CAN_ID_ECU_BRAKE_RANGE 0x719u
typedef struct
{
    uint16_t brake1_low;
    uint16_t brake1_high;
    uint16_t brake2_low;
    uint16_t brake2_high;
} can_ecu_brake_range_t;

static inline void can_ecu_brake_range_pack(const can_ecu_brake_range_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->brake1_low >> 8);
    d[1] = (uint8_t)m->brake1_low;
    d[2] = (uint8_t)((uint16_t)m->brake1_high >> 8);
    d[3] = (uint8_t)m->brake1_high;
    d[4] = (uint8_t)((uint16_t)m->brake2_low >> 8);
    d[5] = (uint8_t)m->brake2_low;
    d[6] = (uint8_t)((uint16_t)m->brake2_high >> 8);
    d[7] = (uint8_t)m->brake2_high;
}

static inline void can_ecu_brake_range_unpack(const uint8_t d[8], can_ecu_brake_range_t *m)
{
    m->brake1_low = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->brake1_high = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->brake2_low = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->brake2_high = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x71A, from the ECU, every 1000 ms */
#define CAN_ID_ECU_SUPPLY 0x71Au
typedef struct
{
    uint16_t supply;                  /* mV */
    int16_t chip_temp;                /* 0.1 C */
    uint16_t supply_dips;
    uint8_t reset_cause;              /* top byte of RCC_CSR */
    bool valid;
} can_ecu_supply_t;

static inline void can_ecu_supply_pack(const can_ecu_supply_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->supply >> 8);
    d[1] = (uint8_t)m->supply;
    d[2] = (uint8_t)((uint16_t)m->chip_temp >> 8);
    d[3] = (uint8_t)m->chip_temp;
    d[4] = (uint8_t)((uint16_t)m->supply_dips >> 8);
    d[5] = (uint8_t)m->supply_dips;
    d[6] = (uint8_t)m->reset_cause;
    d[7] = (uint8_t)((m->valid ? 0x01u : 0u));
}

static inline void can_ecu_supply_unpack(const uint8_t d[8], can_ecu_supply_t *m)
{
    m->supply = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->chip_temp = (int16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->supply_dips = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->reset_cause = d[6];
    m->valid = (d[7] & 0x01u) != 0u;
}

/* 0x71B, from the ECU, every 1000 ms: wrap */
#define CAN_ID_ECU_LIMITER_COUNTS 0x71Bu
typedef struct
{
    uint16_t backoffs;
    uint16_t trips;
    uint16_t data_lost;
    uint16_t too_late;
} can_ecu_limiter_counts_t;

static inline void can_ecu_limiter_counts_pack(const can_ecu_limiter_counts_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->backoffs >> 8);
    d[1] = (uint8_t)m->backoffs;
    d[2] = (uint8_t)((uint16_t)m->trips >> 8);
    d[3] = (uint8_t)m->trips;
    d[4] = (uint8_t)((uint16_t)m->data_lost >> 8);
    d[5] = (uint8_t)m->data_lost;
    d[6] = (uint8_t)((uint16_t)m->too_late >> 8);
    d[7] = (uint8_t)m->too_late;
}

static inline void can_ecu_limiter_counts_unpack(const uint8_t d[8], can_ecu_limiter_counts_t *m)
{
    m->backoffs = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->trips = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->data_lost = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->too_late = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x71C, from the ECU, every 1000 ms */
#define CAN_ID_ECU_LOGGER 0x71Cu
typedef struct
{
    uint32_t rows;
    uint16_t session;
    uint8_t rate;                     /* Hz */
    bool active;
    bool raw_on;
    bool files_open;
    bool card_ok;
} can_ecu_logger_t;

static inline void can_ecu_logger_pack(const can_ecu_logger_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint32_t)m->rows >> 24);
    d[1] = (uint8_t)((uint32_t)m->rows >> 16);
    d[2] = (uint8_t)((uint32_t)m->rows >> 8);
    d[3] = (uint8_t)m->rows;
    d[4] = (uint8_t)((uint16_t)m->session >> 8);
    d[5] = (uint8_t)m->session;
    d[6] = (uint8_t)m->rate;
    d[7] = (uint8_t)((m->active ? 0x01u : 0u) |
                     (m->raw_on ? 0x02u : 0u) |
                     (m->files_open ? 0x04u : 0u) |
                     (m->card_ok ? 0x08u : 0u));
}

static inline void can_ecu_logger_unpack(const uint8_t d[8], can_ecu_logger_t *m)
{
    m->rows = ((uint32_t)d[0] << 24) | ((uint32_t)d[1] << 16) | ((uint32_t)d[2] << 8) | d[3];
    m->session = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->rate = d[6];
    m->active = (d[7] & 0x01u) != 0u;
    m->raw_on = (d[7] & 0x02u) != 0u;
    m->files_open = (d[7] & 0x04u) != 0u;
    m->card_ok = (d[7] & 0x08u) != 0u;
}

/* 0x71D, from the ECU, every 1000 ms */
#define CAN_ID_ECU_LOGGER_RAW 0x71Du
typedef struct
{
    uint32_t records;
    uint16_t dropped;
    uint16_t most_waiting;
} can_ecu_logger_raw_t;

static inline void can_ecu_logger_raw_pack(const can_ecu_logger_raw_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint32_t)m->records >> 24);
    d[1] = (uint8_t)((uint32_t)m->records >> 16);
    d[2] = (uint8_t)((uint32_t)m->records >> 8);
    d[3] = (uint8_t)m->records;
    d[4] = (uint8_t)((uint16_t)m->dropped >> 8);
    d[5] = (uint8_t)m->dropped;
    d[6] = (uint8_t)((uint16_t)m->most_waiting >> 8);
    d[7] = (uint8_t)m->most_waiting;
}

static inline void can_ecu_logger_raw_unpack(const uint8_t d[8], can_ecu_logger_raw_t *m)
{
    m->records = ((uint32_t)d[0] << 24) | ((uint32_t)d[1] << 16) | ((uint32_t)d[2] << 8) | d[3];
    m->dropped = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->most_waiting = (uint16_t)(((uint16_t)d[6] << 8) | d[7]);
}

/* 0x71E, from the ECU, every 1000 ms */
#define CAN_ID_ECU_LOGGER_CARD 0x71Eu
typedef struct
{
    uint16_t write_errors;
    uint16_t card_retries;
    uint16_t event_rows;
    uint8_t last_error;
    uint8_t auto_stops;
} can_ecu_logger_card_t;

static inline void can_ecu_logger_card_pack(const can_ecu_logger_card_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint16_t)m->write_errors >> 8);
    d[1] = (uint8_t)m->write_errors;
    d[2] = (uint8_t)((uint16_t)m->card_retries >> 8);
    d[3] = (uint8_t)m->card_retries;
    d[4] = (uint8_t)((uint16_t)m->event_rows >> 8);
    d[5] = (uint8_t)m->event_rows;
    d[6] = (uint8_t)m->last_error;
    d[7] = (uint8_t)m->auto_stops;
}

static inline void can_ecu_logger_card_unpack(const uint8_t d[8], can_ecu_logger_card_t *m)
{
    m->write_errors = (uint16_t)(((uint16_t)d[0] << 8) | d[1]);
    m->card_retries = (uint16_t)(((uint16_t)d[2] << 8) | d[3]);
    m->event_rows = (uint16_t)(((uint16_t)d[4] << 8) | d[5]);
    m->last_error = d[6];
    m->auto_stops = d[7];
}

/* 0x71F, from the ECU, every 1000 ms */
#define CAN_ID_ECU_FIRMWARE 0x71Fu
typedef struct
{
    uint32_t commit;                  /* first 8 digits in hexadecimal */
    uint32_t uptime;                  /* ms */
} can_ecu_firmware_t;

static inline void can_ecu_firmware_pack(const can_ecu_firmware_t *m, uint8_t d[8])
{
    d[0] = (uint8_t)((uint32_t)m->commit >> 24);
    d[1] = (uint8_t)((uint32_t)m->commit >> 16);
    d[2] = (uint8_t)((uint32_t)m->commit >> 8);
    d[3] = (uint8_t)m->commit;
    d[4] = (uint8_t)((uint32_t)m->uptime >> 24);
    d[5] = (uint8_t)((uint32_t)m->uptime >> 16);
    d[6] = (uint8_t)((uint32_t)m->uptime >> 8);
    d[7] = (uint8_t)m->uptime;
}

static inline void can_ecu_firmware_unpack(const uint8_t d[8], can_ecu_firmware_t *m)
{
    m->commit = ((uint32_t)d[0] << 24) | ((uint32_t)d[1] << 16) | ((uint32_t)d[2] << 8) | d[3];
    m->uptime = ((uint32_t)d[4] << 24) | ((uint32_t)d[5] << 16) | ((uint32_t)d[6] << 8) | d[7];
}

#endif
