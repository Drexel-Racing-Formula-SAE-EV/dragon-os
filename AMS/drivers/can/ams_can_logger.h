/*
 * ams_can_logger.h
 * Author: Mahad Faisal* (2026)
 *
 * Passive in-car AMS dashboard/logger CAN contract.
 *
 * These frames are intended for a read-only ESP32 dashboard/logger node. The
 * ESP32 must not be required for BMS_OK, charger control, ADBMS communication,
 * or any other safety output.
 */

#ifndef INC_EXT_DRIVERS_AMS_CAN_LOGGER_H_
#define INC_EXT_DRIVERS_AMS_CAN_LOGGER_H_

#include <stdint.h>

#include "can/generated/ams_ecu_messages.h"

#define AMS_LOGGER_PROTOCOL_VERSION       4u

/* Test/tuning telemetry is observational and is intentionally absent from a
 * 250-kbit/s image. AMS_ENABLE_TUNING_CAN is defined centrally in app.h so
 * the estimator producer and CAN consumer cannot diverge at compile time. */

#define AMS_TUNING_CAN_FAST_PERIOD_MS 100u
#define AMS_TUNING_CAN_SOP_PERIOD_MS  200u
#define AMS_TUNING_CAN_ACQ_PERIOD_MS 1000u

#define AMS_TUNING_SUPPRESS_PROTECTED_DEADLINE (1u << 0u)
#define AMS_TUNING_SUPPRESS_PROTECTED_LATENCY  (1u << 1u)
#define AMS_TUNING_SUPPRESS_PROTECTED_HAL      (1u << 2u)
#define AMS_TUNING_SUPPRESS_CAN_TASK_DEADLINE  (1u << 3u)
#define AMS_TUNING_SUPPRESS_BUS_HEALTH         (1u << 4u)
#define AMS_TUNING_SUPPRESS_BUILD_INTEGRITY    (1u << 5u)

#define AMS_LOGGER_SNAPSHOT_VERSION       2u

/* A temperature that is not valid. */
#define AMS_LOGGER_TEMP_INVALID_DECI_C    ((uint16_t)0x8000u)

#endif /* INC_EXT_DRIVERS_AMS_CAN_LOGGER_H_ */
