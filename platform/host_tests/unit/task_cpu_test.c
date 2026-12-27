/* task_cpu_test.c. Author: Mahad Faisal* (2026) */
#include <assert.h>
#include <stdio.h>
#include "platform/health/task_cpu.h"
static uint32_t clock_now;
uint32_t task_cpu_test_clock(void) { return clock_now; }
int main(void) {
    int a,b; task_cpu_t row;
    task_cpu_irq_enter(); /* safe before initialization */
    task_cpu_init(); task_cpu_ready(&a,"ADBMS");
    clock_now=10; task_cpu_switch_in(&a,"ADBMS");
    clock_now=30; task_cpu_irq_enter();
    clock_now=35; task_cpu_irq_enter();
    clock_now=40; task_cpu_irq_exit();
    clock_now=50; task_cpu_irq_exit();
    clock_now=70; task_cpu_switch_out(NULL, NULL); task_cpu_ready(&b,"CAN");
    clock_now=90; task_cpu_switch_in(&b,"CAN");
    clock_now=100; task_cpu_switch_out(NULL, NULL);
    assert(task_cpu_row(0,&row) && row.cycles==40 && row.longest==40 && row.longest_ready==10);
    assert(task_cpu_row(1,&row) && row.cycles==10 && row.longest_ready==20);
    assert(task_cpu_irq_cycles()==20);
    clock_now=UINT32_MAX-5; task_cpu_switch_in(&a,"ADBMS");
    clock_now=4; task_cpu_switch_out(NULL, NULL);
    assert(task_cpu_row(0,&row) && row.cycles==50 && row.slices==2);
    task_cpu_clear();
    assert(clock_now==4 && task_cpu_row(0,&row) && row.cycles==0 && row.longest==0);
    assert(task_cpu_irq_cycles()==0);
    int handles[20];
    for(unsigned i=0;i<20;i++) task_cpu_ready(handles+i,"bounded");
    assert(task_cpu_overflow()>0 && !task_cpu_row(16,&row));
    puts("PASS task/IRQ accounting, nested IRQ exclusion, unblock latency, wrap and bounded slots");
}
