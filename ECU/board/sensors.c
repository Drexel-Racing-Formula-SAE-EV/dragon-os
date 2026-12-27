/*
 * sensors.c
 * Author: Mahad Faisal* (2026)
 */
#include "board/sensors.h"

#include "config/ecu_config.h"

#define FITTED ECU_COOLANT_TEMP_PRESSURE_SENSORS_INSTALLED

extern ADC_HandleTypeDef hadc3;
#define ADC3_INPUT(ch) { &hadc3, (ch), ADC_SAMPLETIME_56CYCLES, 10u, false }

/* SEN-04-5 thermistors: fit through the published points 100 F = 500 ohm, 200 F = 75 ohm
 * and 300 F = 19 ohm, not calibrated in a bath yet. 68 to 3815 counts are 155 to -25 C.
 * Pressure sensor: 0.5 to 4.5 V are 0 to 100 psi, behind a 2/3 divider. 290 to 3846
 * counts are 0.35 to 4.65 V. */
const sensor_t ecu_sensors[SENSOR_COUNT] =
{
    [SENSOR_COOLANT_PRESSURE] =
    {
        .name = "coolant pressure", .unit = "psi", .fitted = FITTED, .input = ADC3_INPUT(7u),
        .low = 290u, .high = 3846u, .scale = SENSOR_VOLTS(1.5f, 0.5f, 25.0f, 100.0f),
    },
    [SENSOR_COOLANT_IN] =
    {
        .name = "coolant in", .unit = "C", .fitted = FITTED, .input = ADC3_INPUT(15u),
        .low = 68u, .high = 3815u,
        .scale = SENSOR_THERMISTOR(1000.0f, 1.58954030e-3f, 2.65781670e-4f, -1.04527165e-7f),
    },
    [SENSOR_COOLANT_OUT] =
    {
        .name = "coolant out", .unit = "C", .fitted = FITTED, .input = ADC3_INPUT(14u),
        .low = 68u, .high = 3815u,
        .scale = SENSOR_THERMISTOR(1000.0f, 1.58954030e-3f, 2.65781670e-4f, -1.04527165e-7f),
    },
};
