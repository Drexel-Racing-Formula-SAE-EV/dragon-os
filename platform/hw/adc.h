/*
 * adc.h - one reading of an analog input, for both boards.
 * Author: Mahad Faisal* (2026)
 *
 * Each input is a constant in the board's own files. Nothing here waits longer than
 * the time-out of the input. The caller holds the lock of a shared converter.
 */
#ifndef PLATFORM_HW_ADC_H
#define PLATFORM_HW_ADC_H

#include <stdbool.h>
#include <stdint.h>

#include "stm32f7xx_hal.h"

/* The converter only ever measures this one input, set up by CubeMX. */
#define ADC_FIXED_CHANNEL UINT32_MAX

typedef struct
{
    ADC_HandleTypeDef *adc;
    uint32_t channel;       /* ADC_CHANNEL_x or ADC_FIXED_CHANNEL */
    uint32_t sample_time;   /* ADC_SAMPLETIME_x, not used with a fixed channel */
    uint32_t timeout_ms;
    bool stop_may_fail;     /* true: a reading stays good if the converter then fails to stop */
} adc_t;

/* Point the converter at the input. */
HAL_StatusTypeDef adc_select(const adc_t *input);
/* One conversion of the input that is selected. */
HAL_StatusTypeDef adc_sample(const adc_t *input, uint16_t *count);
/* Both. Only use the count with HAL_OK: after a failure it is what it was before, or
 * the new one if only the stop failed. */
HAL_StatusTypeDef adc_read(const adc_t *input, uint16_t *count);

#endif
