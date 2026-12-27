/* watchdog_test.c - the order in which the watchdog's registers are written, both kinds of start.
 * Author: Mahad Faisal* (2026) */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "check.h"

#define FAKE_STM32F7XX_H
typedef struct { uint32_t KR, PR, RLR, SR; } iwdg_t;
static struct { uint32_t CSR; } rcc;
static iwdg_t regs;
static char order[64];
static uint32_t irq;
/* Every access first notes what the one before wrote. */
static iwdg_t *iwdg(void)
{
    static const struct { uint32_t key; const char *name; } key[] = {{0x5555u, "U"}, {0xAAAAu, "F"}, {0xCCCCu, "S"}};
    for(unsigned i = 0u; i < 3u; i++) if(regs.KR == key[i].key) strcat(order, key[i].name);
    regs.KR = 0u;
    return &regs;
}
#define IWDG (iwdg())
#define RCC (&rcc)
#define IWDG_SR_PVU 1u
#define IWDG_SR_RVU 2u
#define IWDG_SR_WVU 4u
#define RCC_CSR_LSIRDY 2u
static uint32_t __get_PRIMASK(void) { return irq; }
static void __disable_irq(void) { irq = 1u; }
static void __set_PRIMASK(uint32_t v) { irq = v; }

typedef void *TaskHandle_t;
#include "../../hw/watchdog.c"

static uint32_t late_ms, late_feeds;
void late_timer_start(uint32_t ms) { late_ms = ms; }
void late_timer_fed(void) { late_feeds++; }
static bool wrote(const char *what)
{
    (void)iwdg();
    const bool same = strcmp(order, what) == 0;
    if(!same) printf("wrote %s, not %s\n", order, what);
    order[0] = '\0';
    return same;
}

int main(void)
{
    CHECK(watchdog_reload(2000u) == 999u && watchdog_reload(5000u) == 2499u);    /* ECU, AMS */
    CHECK(watchdog_reload(0u) == 0u && watchdog_reload(60000u) == 4094u);

    watchdog_feed();
    CHECK(wrote("") && !watchdog_start_begun());
    CHECK(!watchdog_start(5000u) && watchdog_start_begun() && wrote("S"));      /* its clock isn't ready */
    CHECK(!watchdog_start(5000u) && wrote(""));
    rcc.CSR = 2u; regs.SR = 1u;
    CHECK(!watchdog_start(5000u) && wrote(""));
    regs.SR = 0u;
    CHECK(!watchdog_start(5000u) && wrote("U") && regs.PR == 4u && regs.RLR == 2499u);
    regs.SR = 2u;
    CHECK(!watchdog_start(5000u) && wrote(""));
    regs.SR = 0u; regs.RLR = 1u;
    CHECK(!watchdog_start(5000u) && wrote(""));                                 /* not taken over */
    watchdog_feed(); CHECK(wrote("") && late_ms == 0u);
    regs.RLR = 2499u; irq = 1u;
    CHECK(watchdog_start(5000u) && wrote("F") && late_ms == 5000u && irq == 1u); /* leaves the interrupts as they were */
    irq = 0u; late_ms = 0u;
    CHECK(watchdog_start(5000u) && wrote("") && late_ms == 0u && irq == 0u);
    watchdog_feed(); CHECK(wrote("F") && late_feeds == 1u);
    watchdog_feed_any(); CHECK(wrote("F") && late_feeds == 1u);

    state = IDLE;
    watchdog_start_now(2000u);
    CHECK(wrote("UFS") && regs.PR == 4u && regs.RLR == 999u && late_ms == 2000u);
    watchdog_feed(); CHECK(wrote("F") && late_feeds == 2u);
    puts("PASS watchdog: order of the registers, slow clock, feeding");
    return 0;
}
