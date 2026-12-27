/*
 * pulse_in.h - frequency and high time of a pulse signal, for both boards.
 * Author: Mahad Faisal* (2026)
 *
 * For a timer in PWM input mode: one channel captures the period, a second one the
 * high time. The capture interrupt stores the two together, so a task never mixes
 * the numbers of two pulses.
 */
#ifndef PLATFORM_HW_PULSE_IN_H
#define PLATFORM_HW_PULSE_IN_H

#include <stdbool.h>
#include <stdint.h>

#include "stm32f7xx_hal.h"

typedef struct
{
    TIM_HandleTypeDef *timer;
    uint32_t period_channel;    /* TIM_CHANNEL_x, the one with the interrupt */
    uint32_t high_channel;
    uint32_t timeout_ms;        /* a pulse older than this no longer counts */
} pulse_in_pin_t;

typedef struct
{
    const pulse_in_pin_t *pin;
    uint32_t clock_hz;                  /* that the timer counts with */
    bool started;
    HAL_StatusTypeDef status;           /* of the start */
    /* Written by the interrupt. An odd sequence means it is in the middle of it. */
    volatile uint32_t sequence;
    volatile uint32_t period, high;     /* timer counts */
    volatile uint32_t when_ms;
    volatile uint32_t captures;         /* stops at its maximum */
} pulse_in_t;

typedef enum
{
    PULSE_NONE = 0,  /* no pulse yet, or not started */
    PULSE_OLD,       /* the last one is older than the time-out */
    PULSE_WRONG,     /* no period, or a high time longer than it */
    PULSE_OK,
} pulse_in_state_t;

typedef struct
{
    pulse_in_state_t state;
    float hz, high_percent;     /* 0 unless PULSE_OK */
    uint32_t period, high;      /* timer counts of the last pulse, 0 with PULSE_NONE */
} pulse_in_value_t;

HAL_StatusTypeDef pulse_in_start(pulse_in_t *pulse, const pulse_in_pin_t *pin, uint32_t clock_hz);
/* From HAL_TIM_IC_CaptureCallback(). True if the interrupt was for this input.
 * now_ms has to come from the same clock as in pulse_in_read(). */
bool pulse_in_isr(pulse_in_t *pulse, const TIM_HandleTypeDef *timer, uint32_t now_ms);
pulse_in_value_t pulse_in_read(const pulse_in_t *pulse, uint32_t now_ms);

#endif
