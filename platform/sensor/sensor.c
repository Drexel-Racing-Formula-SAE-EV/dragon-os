/*
 * sensor.c
 * Author: Mahad Faisal* (2026)
 */
#include "platform/sensor/sensor.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static float limit(float value, float lowest, float highest)
{
    return (value < lowest) ? lowest : ((value > highest) ? highest : value);
}

static float scale(const sensor_scale_t *s, float count)
{
    switch(s->kind)
    {
    case SENSOR_KIND_LINE:
        if(s->a == s->b) return s->c;
        return limit(s->c + (((count - s->a) * (s->d - s->c)) / (s->b - s->a)),
                     fminf(s->c, s->d), fmaxf(s->c, s->d));
    case SENSOR_KIND_VOLTS:
        return limit(s->c * ((((count * 3.3f) / 4095.0f) * s->a) - s->b), 0.0f, s->d);
    case SENSOR_KIND_THERMISTOR:
    {
        const float log_r = logf(s->a * count / (4095.0f - count));
        return (1.0f / (s->b + (s->c * log_r) + (s->d * log_r * log_r * log_r))) - 273.15f;
    }
    default:
        return NAN;
    }
}

static sensor_value_t nothing(sensor_state_t state)
{
    return (sensor_value_t){ .state = state, .now = NAN, .smooth = NAN };
}

sensor_value_t sensor_convert(const sensor_t *s, uint16_t count)
{
    sensor_value_t value = nothing((count < s->low) ? SENSOR_TOO_LOW :
                                   ((count > s->high) ? SENSOR_TOO_HIGH : SENSOR_OK));
    value.count = count;
    if(value.state == SENSOR_OK) value.now = value.smooth = scale(&s->scale, (float)count);
    return value;
}

static sensor_value_t read_now(const sensor_t *s)
{
    uint16_t count = 0u;
    if(!s->fitted) return nothing(SENSOR_NOT_FITTED);
    if(adc_read(&s->input, &count) != HAL_OK) return nothing(SENSOR_NO_READING);
    return sensor_convert(s, count);
}

/* Adds oldest first, as the pedal average always did, so the last bit is the same too. */
static void average(const sensor_t *s, sensor_mem_t *mem, sensor_value_t *value)
{
    if((mem == NULL) || (s->average < 2u) || (value->state != SENSOR_OK)) return;
    const uint8_t size = (s->average < SENSOR_AVERAGE_MAX) ? s->average : SENSOR_AVERAGE_MAX;

    mem->last[mem->next] = value->now;
    mem->next = (uint8_t)((mem->next + 1u) % size);
    if(mem->used < size) mem->used++;

    float sum = 0.0f;
    uint8_t at = (mem->used < size) ? 0u : mem->next;
    for(uint8_t i = 0u; i < mem->used; i++)
    {
        sum += mem->last[at];
        at = (uint8_t)((at + 1u) % size);
    }
    value->smooth = sum / (float)mem->used;
}

sensor_value_t sensor_read(const sensor_t *s, sensor_mem_t *mem)
{
    sensor_value_t value = read_now(s);
    average(s, mem, &value);
    return value;
}

sensor_pair_t sensor_read_pair(const sensor_t *a, const sensor_t *b, sensor_mem_t mem[2])
{
    sensor_pair_t pair = { .a = read_now(a), .b = nothing(SENSOR_NO_READING), .gap = NAN };
    if(pair.a.state != SENSOR_NO_READING) pair.b = read_now(b);

    pair.both_read = (pair.a.state > SENSOR_NO_READING) && (pair.b.state > SENSOR_NO_READING);
    pair.both_ok = (pair.a.state == SENSOR_OK) && (pair.b.state == SENSOR_OK);
    if(pair.both_ok)
    {
        pair.gap = fabsf(pair.a.now - pair.b.now);
        if(mem != NULL)
        {
            average(a, &mem[0], &pair.a);
            average(b, &mem[1], &pair.b);
        }
    }
    return pair;
}

void sensor_sweep_add(sensor_sweep_t *sweep, uint16_t count)
{
    if(!sweep->any || (count < sweep->lowest)) sweep->lowest = count;
    if(!sweep->any || (count > sweep->highest)) sweep->highest = count;
    sweep->any = true;
}

const char *sensor_state_name(sensor_state_t state)
{
    switch(state)
    {
    case SENSOR_NOT_FITTED: return "not fitted";
    case SENSOR_NO_READING: return "no reading";
    case SENSOR_TOO_LOW:    return "too low";
    case SENSOR_TOO_HIGH:   return "too high";
    case SENSOR_OK:         return "ok";
    default:                return "?";
    }
}

int sensor_print(char *line, size_t size, const sensor_t *s, const sensor_value_t *value)
{
    char count[8] = "--";
    char number[24] = "--";
    if(value->state > SENSOR_NO_READING) (void)snprintf(count, sizeof(count), "%u", (unsigned)value->count);
    if(value->state == SENSOR_OK)
    {
        /* By hand: the firmware's printf may be built without floats. */
        const long tenths = lroundf(value->now * 10.0f);
        const unsigned long size_of = (unsigned long)labs(tenths);
        (void)snprintf(number, sizeof(number), "%s%lu.%lu", (tenths < 0) ? "-" : "", size_of / 10u, size_of % 10u);
    }
    return snprintf(line, size, "%-16s %5s %8s %-4s %s", s->name, count, number, s->unit, sensor_state_name(value->state));
}
