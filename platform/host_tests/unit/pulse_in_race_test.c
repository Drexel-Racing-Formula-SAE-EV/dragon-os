/* A signal that fires while it is read: every value has to belong to one pulse.
 * The signal handler stands in for the interrupt, on one core as on the board.
 * Author: Mahad Faisal* (2026) */
#include <signal.h>
#include <string.h>
#include <sys/time.h>

#include "check.h"
#include "platform/hw/pulse_in.h"

static TIM_TypeDef registers;
static TIM_HandleTypeDef timer = { &registers };
static const pulse_in_pin_t pin = { &timer, TIM_CHANNEL_1, TIM_CHANNEL_2, 1000u };
static pulse_in_t in;
static volatile sig_atomic_t fired;

HAL_StatusTypeDef HAL_TIM_Base_Start(TIM_HandleTypeDef *t) { (void)t; return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_IC_Start_IT(TIM_HandleTypeDef *t, uint32_t c) { (void)t; (void)c; return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_IC_Start(TIM_HandleTypeDef *t, uint32_t c) { (void)t; (void)c; return HAL_OK; }
uint32_t HAL_TIM_ReadCapturedValue(TIM_HandleTypeDef *t, uint32_t c) { return *(&t->Instance->CCR1 + c / 4u); }

static void interrupt(int number)
{
    (void)number;
    fired++;
    registers.CCR1 = 1000u + (uint32_t)fired;
    registers.CCR2 = 500u + (uint32_t)fired;    /* always 500 less */
    (void)pulse_in_isr(&in, &timer, 0u);
}

int main(void)
{
    CHECK(pulse_in_start(&in, &pin, 1000000u) == HAL_OK);
    interrupt(0);
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = interrupt;
    CHECK(sigaction(SIGALRM, &action, NULL) == 0);
    const struct itimerval every = { { 0, 20 }, { 0, 20 } };
    CHECK(setitimer(ITIMER_REAL, &every, NULL) == 0);
    unsigned long reads = 0u;
    while(fired < 20000)
    {
        const pulse_in_value_t v = pulse_in_read(&in, 0u);
        reads++;
        if(v.state != PULSE_NONE) CHECK(v.state == PULSE_OK && (v.period - v.high) == 500u);
    }
    printf("pulse_in race ok: %lu reads, %d interrupts\n", reads, (int)fired);
    return 0;
}
