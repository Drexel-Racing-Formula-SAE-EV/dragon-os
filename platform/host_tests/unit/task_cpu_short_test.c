/* task_cpu_short_test.c - the short version of task_cpu.c, as on the ECU.
 * Author: Mahad Faisal* (2026) */
#include <assert.h>
#include <stdio.h>
#include "platform/health/task_cpu.h"

static uint32_t clock_now;
uint32_t task_cpu_test_clock(void) { return clock_now; }

int main(void)
{
    static int a, b, many[20];
    task_cpu_t t;
    assert(!task_cpu_get(&a, &t) && !task_cpu_get(NULL, &t));
    clock_now = 500u; task_cpu_switch_out(&a, NULL);    /* the start-up before it isn't its time */
    assert(task_cpu_get(&a, &t) && t.cycles == 0u && t.longest == 0u);
    clock_now = 530u; task_cpu_switch_out(&b, NULL);
    clock_now = 540u; task_cpu_switch_out(&a, NULL);
    assert(task_cpu_get(&b, &t) && t.task == &b && t.cycles == 30u && t.longest == 30u);
    clock_now = UINT32_MAX - 4u; task_cpu_switch_out(&b, NULL);
    clock_now = 5u; task_cpu_switch_out(&a, NULL);      /* over the end of the counter */
    assert(task_cpu_get(&a, &t) && t.cycles == 20u && t.longest == 10u);
    for(uint32_t i = 0u; i < 20u; i++) task_cpu_switch_out(&many[i], NULL);
    assert(task_cpu_get(&many[13], &t) && !task_cpu_get(&many[14], &t));
    assert(task_cpu_get(&a, &t) && t.cycles == 20u);
    puts("PASS task time, short version: start-up, wrap and full table");
    return 0;
}
