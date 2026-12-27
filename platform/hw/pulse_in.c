/*
 * pulse_in.c
 * Author: Mahad Faisal* (2026)
 */
#include "platform/hw/pulse_in.h"
#include "platform/lib/num.h"

#include <stdatomic.h>
#include <stddef.h>

/* The interrupt and the reader share one core, so only the compiler has to keep the order. */
#define KEEP_ORDER() atomic_signal_fence(memory_order_seq_cst)

HAL_StatusTypeDef pulse_in_start(pulse_in_t *pulse, const pulse_in_pin_t *pin, uint32_t clock_hz)
{
    if(pulse == NULL) return HAL_ERROR;
    *pulse = (pulse_in_t){ .pin = pin, .clock_hz = clock_hz, .status = HAL_ERROR };
    if((pin == NULL) || (pin->timer == NULL) || (clock_hz == 0u)) return HAL_ERROR;

    HAL_StatusTypeDef status = HAL_TIM_Base_Start(pin->timer);
    if(status == HAL_OK) status = HAL_TIM_IC_Start_IT(pin->timer, pin->period_channel);
    if(status == HAL_OK) status = HAL_TIM_IC_Start(pin->timer, pin->high_channel);
    pulse->status = status;
    pulse->started = (status == HAL_OK);
    return status;
}

bool pulse_in_isr(pulse_in_t *pulse, const TIM_HandleTypeDef *timer, uint32_t now_ms)
{
    if((pulse == NULL) || !pulse->started || (timer != pulse->pin->timer)) return false;

    const uint32_t odd = pulse->sequence | 1u;
    pulse->sequence = odd;
    KEEP_ORDER();
    pulse->period = HAL_TIM_ReadCapturedValue(pulse->pin->timer, pulse->pin->period_channel);
    pulse->high = HAL_TIM_ReadCapturedValue(pulse->pin->timer, pulse->pin->high_channel);
    pulse->when_ms = now_ms;
    sat_count_volatile(&pulse->captures);
    KEEP_ORDER();
    pulse->sequence = odd + 1u;
    return true;
}

pulse_in_value_t pulse_in_read(const pulse_in_t *pulse, uint32_t now_ms)
{
    pulse_in_value_t value = { .state = PULSE_NONE };
    if((pulse == NULL) || !pulse->started) return value;

    /* An interrupt in between means read it again. Three in a row do not happen on the board. */
    uint32_t period = 0u, high = 0u, when = 0u;
    bool whole = false;
    for(uint32_t attempt = 0u; (attempt < 3u) && !whole; attempt++)
    {
        const uint32_t before = pulse->sequence;
        KEEP_ORDER();
        period = pulse->period;
        high = pulse->high;
        when = pulse->when_ms;
        const bool any = pulse->captures != 0u;
        KEEP_ORDER();
        whole = any && ((before & 1u) == 0u) && (before == pulse->sequence);
    }
    if(!whole) return value;

    value.period = period;
    value.high = high;
    /* Negative: captured after the caller took the time, so it is new. */
    const int32_t age_ms = (int32_t)(now_ms - when);
    if((age_ms > 0) && ((uint32_t)age_ms > pulse->pin->timeout_ms))
    {
        value.state = PULSE_OLD;
    }
    else if((period == 0u) || (high > period))
    {
        value.state = PULSE_WRONG;
    }
    else
    {
        value.state = PULSE_OK;
        value.hz = (float)pulse->clock_hz / (float)period;
        value.high_percent = ((float)high * 100.0f) / (float)period;
    }
    return value;
}
