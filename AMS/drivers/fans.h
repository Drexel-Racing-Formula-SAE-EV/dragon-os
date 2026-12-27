/*
 * fans.h
 *
 *  Created on: Jan 22, 2024
 *      Author: Mahad Faisal* (current implementation, 2026)
 *      First version by: Cassius Garcia
 */

#ifndef INC_FANS_H_
#define INC_FANS_H_

#include <stdint.h>

typedef enum
{
    FAN_CONTROL_REASON_OFF_COOL = 0,
    FAN_CONTROL_REASON_RAMP,
    FAN_CONTROL_REASON_MIN_HYSTERESIS,
    FAN_CONTROL_REASON_CHARGE_WARM,
    FAN_CONTROL_REASON_MAX_TEMP,
    FAN_CONTROL_REASON_TEMP_INVALID,
    FAN_CONTROL_REASON_TEMP_FAULT,
    FAN_CONTROL_REASON_DRIVER_FAULT
} fan_control_reason_t;

const char *fan_control_reason_str(uint8_t reason);

#endif /* INC_FANS_H_ */
