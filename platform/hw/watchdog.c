/* watchdog.c - see watchdog.h. Author: Mahad Faisal* (2026) */
#include "platform/hw/watchdog.h"

#include "platform/health/late_timer.h"

#define KEY_UNLOCK 0x5555u      /* PR and RLR may be written */
#define KEY_FEED   0xAAAAu
#define KEY_START  0xCCCCu

static enum { IDLE, WAIT_CLOCK, WAIT_UPDATE, STARTED } state;

static void write_time(uint32_t reload)
{
    IWDG->KR = KEY_UNLOCK;
    IWDG->PR = WATCHDOG_PRESCALER;
    IWDG->RLR = reload;
}

bool watchdog_start(uint32_t timeout_ms)
{
    /* The time crosses into the slow clock. It stays pending between the calls, so another
     * call cannot restart it. */
    const uint32_t busy = IWDG_SR_PVU | IWDG_SR_RVU | IWDG_SR_WVU;
    const uint32_t reload = watchdog_reload(timeout_ms);
    const uint32_t irq = __get_PRIMASK();
    __disable_irq();
    if(state == IDLE)
    {
        IWDG->KR = KEY_START;
        state = WAIT_CLOCK;
    }
    if(state == WAIT_CLOCK)
    {
        if(((RCC->CSR & RCC_CSR_LSIRDY) != 0u) && ((IWDG->SR & busy) == 0u))
        {
            write_time(reload);
            state = WAIT_UPDATE;
        }
    }
    else if((state == WAIT_UPDATE) && ((IWDG->SR & busy) == 0u) &&
            (IWDG->PR == WATCHDOG_PRESCALER) && (IWDG->RLR == reload))
    {
        IWDG->KR = KEY_FEED;
        state = STARTED;
        late_timer_start(timeout_ms);
    }
    const bool started = (state == STARTED);
    __set_PRIMASK(irq);
    return started;
}

bool watchdog_start_begun(void) { return state != IDLE; }

void watchdog_start_now(uint32_t timeout_ms)
{
    write_time(watchdog_reload(timeout_ms));
    IWDG->KR = KEY_FEED;        /* load the counter */
    IWDG->KR = KEY_START;
    state = STARTED;
    late_timer_start(timeout_ms);
}

void watchdog_feed(void)
{
    if(state != STARTED) return;
    IWDG->KR = KEY_FEED;
    late_timer_fed();
}
