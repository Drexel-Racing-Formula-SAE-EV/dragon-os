/* platform/hw/pulse_in.c: IMD and coolant flow, also with the interrupt in the middle of a read.
 * Author: Mahad Faisal* (2026) */
#include <string.h>

#include "check.h"
#include "platform/hw/pulse_in.h"

static TIM_TypeDef registers, other_registers;
static TIM_HandleTypeDef timer = { &registers }, other = { &other_registers };
static const pulse_in_pin_t imd = { &timer, TIM_CHANNEL_1, TIM_CHANNEL_2, 250u };
static int calls, fail_call;

static HAL_StatusTypeDef call(void)
{
    calls++;
    return (calls == fail_call) ? HAL_BUSY : HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_Base_Start(TIM_HandleTypeDef *t) { (void)t; return call(); }
HAL_StatusTypeDef HAL_TIM_IC_Start_IT(TIM_HandleTypeDef *t, uint32_t c) { (void)t; CHECK(c == TIM_CHANNEL_1); return call(); }
HAL_StatusTypeDef HAL_TIM_IC_Start(TIM_HandleTypeDef *t, uint32_t c) { (void)t; CHECK(c == TIM_CHANNEL_2); return call(); }
uint32_t HAL_TIM_ReadCapturedValue(TIM_HandleTypeDef *t, uint32_t c) { return *(&t->Instance->CCR1 + c / 4u); }

static void pulse(pulse_in_t *in, uint32_t period, uint32_t high, uint32_t now)
{
    registers.CCR1 = period;
    registers.CCR2 = high;
    CHECK(pulse_in_isr(in, &timer, now));
}

int main(void)
{
    pulse_in_t in;
    pulse_in_value_t v;

    /* Any step of the start fails: no captures. */
    for(fail_call = 1; fail_call <= 3; fail_call++)
    {
        calls = 0;
        memset(&in, 0xAA, sizeof(in));
        CHECK(pulse_in_start(&in, &imd, 108000000u) == HAL_BUSY && !in.started && in.status == HAL_BUSY);
        CHECK(calls == fail_call && !pulse_in_isr(&in, &timer, 0u) && in.captures == 0u);
        CHECK(pulse_in_read(&in, 0u).state == PULSE_NONE);
    }
    fail_call = 0;
    memset(&in, 0, sizeof(in));
    CHECK(!pulse_in_isr(&in, &timer, 0u) && pulse_in_read(&in, 0u).state == PULSE_NONE);
    CHECK(pulse_in_start(&in, &imd, 0u) != HAL_OK && pulse_in_start(&in, NULL, 1u) != HAL_OK);
    CHECK(!in.started && pulse_in_start(NULL, &imd, 1u) != HAL_OK);
    CHECK(pulse_in_read(NULL, 0u).state == PULSE_NONE && !pulse_in_isr(NULL, &timer, 0u));

    calls = 0;
    CHECK(pulse_in_start(&in, &imd, 108000000u) == HAL_OK && in.started && calls == 3);
    v = pulse_in_read(&in, 5u);
    CHECK(v.state == PULSE_NONE && v.hz == 0.0f && v.high_percent == 0.0f && v.period == 0u);

    /* Another timer's interrupt is left alone. */
    CHECK(!pulse_in_isr(&in, &other, 1u) && !pulse_in_isr(&in, NULL, 1u) && in.captures == 0u);

    /* IMD at 10 Hz, half of it high. */
    pulse(&in, 10800000u, 5400000u, 1000u);
    v = pulse_in_read(&in, 1250u);
    CHECK(v.state == PULSE_OK && v.hz == 10.0f && v.high_percent == 50.0f);
    CHECK(v.period == 10800000u && v.high == 5400000u && in.captures == 1u);
    v = pulse_in_read(&in, 1251u);
    CHECK(v.state == PULSE_OLD && v.hz == 0.0f && v.high_percent == 0.0f && v.period == 10800000u);
    /* A capture between taking the time and the read is new, not 49 days old. */
    CHECK(pulse_in_read(&in, 999u).state == PULSE_OK);
    /* The millisecond clock starts over after 49 days. */
    pulse(&in, 100u, 50u, UINT32_MAX - 10u);
    CHECK(pulse_in_read(&in, 100u).state == PULSE_OK && pulse_in_read(&in, 240u).state == PULSE_OLD);

    /* Counts that cannot be: no number comes out. */
    pulse(&in, 0u, 0u, 10u);
    CHECK(pulse_in_read(&in, 10u).state == PULSE_WRONG && pulse_in_read(&in, 10u).hz == 0.0f);
    pulse(&in, 100u, 101u, 10u);
    v = pulse_in_read(&in, 10u);
    CHECK(v.state == PULSE_WRONG && v.hz == 0.0f && v.high_percent == 0.0f && v.high == 101u);
    pulse(&in, 100u, 100u, 10u);
    CHECK(pulse_in_read(&in, 10u).high_percent == 100.0f);
    pulse(&in, UINT32_MAX, UINT32_MAX, 10u);
    CHECK(pulse_in_read(&in, 10u).high_percent == 100.0f);

    /* An interrupt that never finished its pair: nothing is read from it. */
    in.sequence++;
    CHECK(pulse_in_read(&in, 10u).state == PULSE_NONE);
    pulse(&in, 200u, 50u, 20u);
    CHECK((in.sequence & 1u) == 0u && pulse_in_read(&in, 20u).high_percent == 25.0f);

    in.captures = UINT32_MAX;
    pulse(&in, 200u, 50u, 20u);
    CHECK(in.captures == UINT32_MAX);
    puts("pulse_in ok");
    return 0;
}
