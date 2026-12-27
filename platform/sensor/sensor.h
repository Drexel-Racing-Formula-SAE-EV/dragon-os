/*
 * sensor.h - analog sensors, one constant sensor_t for each, for both boards.
 * Author: Mahad Faisal* (2026)
 *
 * A reading is always a value and a state. What a bad reading means, and how long it
 * may last, is decided by the task that asks: nothing here knows about faults or time.
 * The caller holds the lock of a shared converter.
 *
 * A new sensor needs its sensor_t in the board's sensor table and nothing else.
 */
#ifndef PLATFORM_SENSOR_H
#define PLATFORM_SENSOR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "platform/hw/adc.h"

#define SENSOR_AVERAGE_MAX 10u

typedef enum
{
    SENSOR_NOT_FITTED = 0,
    SENSOR_NO_READING,      /* the converter gave none */
    SENSOR_TOO_LOW,         /* the voltage, as with a wire to ground */
    SENSOR_TOO_HIGH,        /* the voltage, as with an open wire */
    SENSOR_OK,
} sensor_state_t;

typedef enum { SENSOR_KIND_LINE, SENSOR_KIND_VOLTS, SENSOR_KIND_THERMISTOR } sensor_kind_t;

typedef struct
{
    sensor_kind_t kind;
    float a, b, c, d;
} sensor_scale_t;

/* Straight between two points: count_0 gives value_0, count_1 gives value_1. count_0 may
 * be the higher one. Outside of them the value stays at the nearer end. */
#define SENSOR_LINE(count_0, count_1, value_0, value_1) \
    { SENSOR_KIND_LINE, (float)(count_0), (float)(count_1), (float)(value_0), (float)(value_1) }
/* A voltage behind a divider: sensor volts per pin volt, volts at 0, units per volt, highest value. */
#define SENSOR_VOLTS(divider, volts_at_0, per_volt, highest) \
    { SENSOR_KIND_VOLTS, (divider), (volts_at_0), (per_volt), (highest) }
/* To ground with a pull-up in ohm. Steinhart-Hart A, B, C. The value is in C. */
#define SENSOR_THERMISTOR(pull_up_ohm, sh_a, sh_b, sh_c) \
    { SENSOR_KIND_THERMISTOR, (pull_up_ohm), (sh_a), (sh_b), (sh_c) }

typedef struct
{
    const char *name;
    const char *unit;
    bool fitted;
    adc_t input;
    uint16_t low, high;     /* counts that are possible, both included. A thermistor needs
                             * them inside 1 to 4094 */
    sensor_scale_t scale;
    uint8_t average;        /* readings in `smooth`, up to SENSOR_AVERAGE_MAX. 0 and 1: no average */
} sensor_t;

/* The last good readings of one sensor. Starts as zeros. */
typedef struct
{
    float last[SENSOR_AVERAGE_MAX];
    uint8_t next, used;
} sensor_mem_t;

typedef struct
{
    sensor_state_t state;
    float now;              /* this reading. NAN unless SENSOR_OK */
    float smooth;           /* the average with the ones before it. NAN unless SENSOR_OK */
    uint16_t count;         /* what the converter gave, 0 if nothing */
} sensor_value_t;

/* Two sensors that measure the same thing. */
typedef struct
{
    sensor_value_t a, b;
    bool both_read;         /* the converter gave a count for both */
    bool both_ok;           /* both SENSOR_OK. Otherwise neither one went into its average */
    float gap;              /* between the two `now`, never negative. NAN unless both_ok */
} sensor_pair_t;

/* One conversion. mem may be NULL for a sensor without an average. */
sensor_value_t sensor_read(const sensor_t *s, sensor_mem_t *mem);
/* a first. If that gives no reading, b is not read. A bad one keeps both out of their averages. */
sensor_pair_t sensor_read_pair(const sensor_t *a, const sensor_t *b, sensor_mem_t mem[2]);
/* Only the scaling: what this count means, without an average. */
sensor_value_t sensor_convert(const sensor_t *s, uint16_t count);

/* Lowest and highest count seen, to calibrate a sensor. Starts as zeros, and zeros start it again. */
typedef struct
{
    uint16_t lowest, highest;
    bool any;
} sensor_sweep_t;

void sensor_sweep_add(sensor_sweep_t *sweep, uint16_t count);

const char *sensor_state_name(sensor_state_t state);
/* One line for a command: name, count, value with one decimal and unit, state. */
int sensor_print(char *line, size_t size, const sensor_t *s, const sensor_value_t *value);

#endif
