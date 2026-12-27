/*
 * pwm.c
 * Author: Mahad Faisal* (2026)
 */
#include "platform/hw/pwm.h"

#include <math.h>
#include <stddef.h>

HAL_StatusTypeDef pwm_start(pwm_t *pwm, const pwm_pin_t *pin)
{
    if(pwm == NULL) return HAL_ERROR;
    *pwm = (pwm_t){ .pin = pin, .status = HAL_ERROR };
    if((pin == NULL) || (pin->timer == NULL) || (pin->full == 0u)) return HAL_ERROR;

    __HAL_TIM_SET_COMPARE(pin->timer, pin->channel, 0u);
    pwm->status = HAL_TIM_PWM_Start(pin->timer, pin->channel);
    pwm->started = (pwm->status == HAL_OK);
    return pwm->status;
}

HAL_StatusTypeDef pwm_set(pwm_t *pwm, float percent)
{
    if((pwm == NULL) || !pwm->started) return HAL_ERROR;
    const pwm_pin_t *const pin = pwm->pin;

    if(!isfinite(percent))
    {
        if(pin->not_a_number == PWM_KEEP) return HAL_ERROR;
        percent = 0.0f;
    }
    percent = (percent > 100.0f) ? 100.0f : ((percent < 0.0f) ? 0.0f : percent);
    pwm->percent = percent;
    __HAL_TIM_SET_COMPARE(pin->timer, pin->channel,
                          (uint32_t)(((double)pin->full * (double)percent) / 100.0));
    return HAL_OK;
}
