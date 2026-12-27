/*
 * adc.c
 * Author: Mahad Faisal* (2026)
 */
#include "platform/hw/adc.h"

HAL_StatusTypeDef adc_select(const adc_t *input)
{
    if((input == NULL) || (input->adc == NULL)) return HAL_ERROR;
    if(input->channel == ADC_FIXED_CHANNEL) return HAL_OK;

    ADC_ChannelConfTypeDef config = {0};
    config.Channel = input->channel;
    config.Rank = ADC_REGULAR_RANK_1;
    config.SamplingTime = input->sample_time;
    return HAL_ADC_ConfigChannel(input->adc, &config);
}

HAL_StatusTypeDef adc_sample(const adc_t *input, uint16_t *count)
{
    if((input == NULL) || (input->adc == NULL) || (count == NULL)) return HAL_ERROR;

    HAL_StatusTypeDef status = HAL_ADC_Start(input->adc);
    if(status != HAL_OK) return status;

    status = HAL_ADC_PollForConversion(input->adc, input->timeout_ms);
    if(status == HAL_OK) *count = (uint16_t)HAL_ADC_GetValue(input->adc);

    const HAL_StatusTypeDef stopped = HAL_ADC_Stop(input->adc);
    return ((status == HAL_OK) && !input->stop_may_fail) ? stopped : status;
}

HAL_StatusTypeDef adc_read(const adc_t *input, uint16_t *count)
{
    const HAL_StatusTypeDef status = adc_select(input);
    return (status == HAL_OK) ? adc_sample(input, count) : status;
}
