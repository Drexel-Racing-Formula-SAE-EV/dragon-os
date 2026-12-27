/*
 * sensors.h - the analog sensors of the ECU that go through platform/sensor.
 * Author: Mahad Faisal* (2026)
 *
 * A new sensor needs a name here and a row in sensors.c. The pedal and brake sensors
 * still have their own drivers.
 */
#ifndef ECU_SENSORS_H
#define ECU_SENSORS_H

#include "platform/sensor/sensor.h"

typedef enum { SENSOR_COOLANT_PRESSURE, SENSOR_COOLANT_IN, SENSOR_COOLANT_OUT, SENSOR_COUNT } sensor_id_t;

extern const sensor_t ecu_sensors[SENSOR_COUNT];

#endif
