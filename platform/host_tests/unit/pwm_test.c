/* platform/hw/pwm.c: the same compare values as the fan and pump code it replaces.
 * Author: Mahad Faisal* (2026) */
#include <math.h>
#include <string.h>

#include "check.h"
#include "platform/hw/pwm.h"

static TIM_TypeDef registers;
static TIM_HandleTypeDef timer = { &registers };
static HAL_StatusTypeDef start_answer;
static uint32_t started_channel, compare_at_start;

HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *t, uint32_t channel)
{
    started_channel = channel;
    compare_at_start = *(&t->Instance->CCR1 + channel / 4u);
    return start_answer;
}

/* What the boards did: AMS drivers/fans.c and ECU drivers/outputs/pwm.c. */
static uint32_t fan_before(uint32_t full, float percent)
{
    if(!isfinite(percent)) percent = 0.0f;
    else if(percent > 100.0f) percent = 100.0f;
    else if(percent < 0.0f) percent = 0.0f;
    if(percent >= 100.0f) return full;
    return (uint32_t)(((double)full * (double)percent) / 100.0);
}
static uint32_t pump_before(uint32_t full, float percent)
{
    if(percent > 100.0f) percent = 100.0f;
    else if(percent < 0.0f) percent = 0.0f;
    return (uint32_t)(((float)full * percent) / 100.0f);
}

int main(void)
{
    static const pwm_pin_t fan = { &timer, TIM_CHANNEL_2, 3360u, PWM_OFF };
    static const pwm_pin_t pump = { &timer, TIM_CHANNEL_3, 59999u, PWM_KEEP };
    static const pwm_pin_t light = { &timer, TIM_CHANNEL_4, 65535u, PWM_KEEP };
    pwm_t out;
    memset(&out, 0, sizeof(out));

    /* Nothing moves before a start, or after one that failed. */
    CHECK(pwm_set(&out, 50.0f) != HAL_OK && pwm_set(NULL, 50.0f) != HAL_OK);
    registers.CCR2 = 99u;
    start_answer = HAL_ERROR;
    CHECK(pwm_start(&out, &fan) == HAL_ERROR && !out.started && out.status == HAL_ERROR);
    CHECK(registers.CCR2 == 0u);
    CHECK(pwm_set(&out, 50.0f) != HAL_OK && registers.CCR2 == 0u && out.percent == 0.0f);

    /* Off before the pin starts to switch. */
    start_answer = HAL_OK;
    registers.CCR2 = 99u;
    CHECK(pwm_start(&out, &fan) == HAL_OK && out.started && out.status == HAL_OK);
    CHECK(started_channel == TIM_CHANNEL_2 && compare_at_start == 0u && registers.CCR2 == 0u);

    CHECK(pwm_set(&out, 100.0f) == HAL_OK && registers.CCR2 == 3360u);
    CHECK(pwm_set(&out, 250.0f) == HAL_OK && registers.CCR2 == 3360u && out.percent == 100.0f);
    CHECK(pwm_set(&out, -1.0f) == HAL_OK && registers.CCR2 == 0u && out.percent == 0.0f);

    /* Not a number: a fan goes off, the pump stays and says so. */
    static const float odd[] = { NAN, INFINITY, -INFINITY };
    pwm_t p;
    CHECK(pwm_start(&p, &pump) == HAL_OK);
    for(unsigned i = 0u; i < 3u; i++)
    {
        CHECK(pwm_set(&out, 50.0f) == HAL_OK && registers.CCR2 == 1680u);
        CHECK(pwm_set(&out, odd[i]) == HAL_OK && registers.CCR2 == 0u && out.percent == 0.0f);
        CHECK(pwm_set(&p, 50.0f) == HAL_OK && registers.CCR3 == 29999u);
        CHECK(pwm_set(&p, odd[i]) == HAL_ERROR && registers.CCR3 == 29999u && p.percent == 50.0f);
    }

    /* Fans: every value the same. Pump and light: the same for whole percents. In between, the
     * ECU rounded in single precision, which could end one count of 60,000 away. */
    /* 78.4523773 % is one of the values where single precision gives 2636. */
    CHECK(pwm_set(&out, 78.4523773f) == HAL_OK && registers.CCR2 == 2635u);
    pwm_t l;
    CHECK(pwm_start(&l, &light) == HAL_OK);
    for(int i = -1000; i <= 101000; i++)
    {
        const float percent = (float)i / 1000.0f;
        CHECK(pwm_set(&out, percent) == HAL_OK && registers.CCR2 == fan_before(3360u, percent));
        CHECK(pwm_set(&p, percent) == HAL_OK && pwm_set(&l, percent) == HAL_OK);
        const int64_t pump_off = (int64_t)registers.CCR3 - pump_before(59999u, percent);
        const int64_t light_off = (int64_t)registers.CCR4 - pump_before(65535u, percent);
        const int64_t most = ((i % 1000) == 0) ? 0 : 1;
        CHECK(llabs(pump_off) <= most && llabs(light_off) <= most);
    }

    static const pwm_pin_t no_timer = { NULL, TIM_CHANNEL_1, 10u, PWM_OFF };
    static const pwm_pin_t no_full = { &timer, TIM_CHANNEL_1, 0u, PWM_OFF };
    CHECK(pwm_start(&out, NULL) != HAL_OK && !out.started);
    CHECK(pwm_start(&out, &no_timer) != HAL_OK && pwm_start(&out, &no_full) != HAL_OK);
    CHECK(pwm_set(&out, 10.0f) != HAL_OK && pwm_start(NULL, &fan) != HAL_OK);
    puts("pwm ok");
    return 0;
}
