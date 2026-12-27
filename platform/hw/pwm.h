/*
 * pwm.h - PWM output in percent, for both boards.
 * Author: Mahad Faisal* (2026)
 */
#ifndef PLATFORM_HW_PWM_H
#define PLATFORM_HW_PWM_H

#include <stdbool.h>
#include <stdint.h>

#include "stm32f7xx_hal.h"

/* What the output does when it is asked for something that is not a number. */
typedef enum
{
    PWM_KEEP,    /* stays as it is, and the call fails */
    PWM_OFF,     /* goes to 0 %, and the call succeeds */
} pwm_not_a_number_t;

typedef struct
{
    TIM_HandleTypeDef *timer;
    uint32_t channel;       /* TIM_CHANNEL_x */
    uint32_t full;          /* compare value at 100 % */
    pwm_not_a_number_t not_a_number;
} pwm_pin_t;

typedef struct
{
    const pwm_pin_t *pin;
    float percent;              /* what the output is set to now */
    bool started;
    HAL_StatusTypeDef status;   /* of the start */
} pwm_t;

/* Starts at 0 %. */
HAL_StatusTypeDef pwm_start(pwm_t *pwm, const pwm_pin_t *pin);
/* Below 0 and above 100 are cut off. Fails if the output was never started. */
HAL_StatusTypeDef pwm_set(pwm_t *pwm, float percent);

#endif
