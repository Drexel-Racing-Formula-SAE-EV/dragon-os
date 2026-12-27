/* A converter for tests: every step can fail, and it writes down what was asked of it.
 * Author: Mahad Faisal* (2026) */
#ifndef ADC_FAKE_H
#define ADC_FAKE_H
#include <stdbool.h>
#include <string.h>
#include "stm32f7xx_hal.h"

static struct
{
    HAL_StatusTypeDef config, start, poll, stop;    /* what each step answers */
    uint16_t count[20];                             /* of each channel */
    ADC_ChannelConfTypeDef selected;
    uint32_t timeout;
    int configs, starts, stops;
    bool running;
} adc_fake;

HAL_StatusTypeDef HAL_ADC_ConfigChannel(ADC_HandleTypeDef *adc, ADC_ChannelConfTypeDef *config)
{
    (void)adc;
    adc_fake.configs++;
    if(adc_fake.config == HAL_OK) adc_fake.selected = *config;
    return adc_fake.config;
}
HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef *adc)
{
    (void)adc;
    adc_fake.starts++;
    adc_fake.running = (adc_fake.start == HAL_OK);
    return adc_fake.start;
}
HAL_StatusTypeDef HAL_ADC_PollForConversion(ADC_HandleTypeDef *adc, uint32_t timeout)
{
    (void)adc;
    adc_fake.timeout = timeout;
    return adc_fake.running ? adc_fake.poll : HAL_ERROR;
}
uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef *adc)
{
    (void)adc;
    return adc_fake.count[adc_fake.selected.Channel];
}
HAL_StatusTypeDef HAL_ADC_Stop(ADC_HandleTypeDef *adc)
{
    (void)adc;
    adc_fake.stops++;
    adc_fake.running = false;
    return adc_fake.stop;
}
#endif
