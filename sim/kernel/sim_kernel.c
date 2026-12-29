/* sim_kernel.c - see sim_kernel.h. Author: Mahad Faisal (2026) */
#include "sim/kernel/sim_kernel.h"

#include <stdio.h>
#include <stdlib.h>
#include <ucontext.h>

/* The kernel's scheduler itself, so that the tick count below can be set. */
#include "third_party/FreeRTOS/tasks.c"
#include "semphr.h"

#define TICK_US 1000u
#define TASKS_MAX 32u
#define PC_STACK_BYTES (512u * 1024u)

typedef struct
{
    ucontext_t context;
    TaskFunction_t run;
    void *argument;
    uint32_t runs;
} sim_task_t;

typedef struct
{
    uint64_t at;
    SemaphoreHandle_t wake;
    StaticSemaphore_t storage;
} sleeper_t;

uint64_t sim_now;

static sim_task_t tasks[TASKS_MAX];
static uint32_t task_count;
static sleeper_t sleepers[TASKS_MAX];
static ucontext_t test_program;
static bool started;
static bool in_task;            /* a task runs, not the test program */
static bool busy;               /* a task was, when the test program went on */
static uint64_t run_end;
static uint64_t hw_at = SIM_NEVER;
static uint32_t late_ticks;     /* came during a critical section */
static uint32_t critical, interrupt;
static bool switch_wanted;
static TickType_t first_tick;

void sim_set_tick(uint32_t tick) { xTickCount = tick; }
bool sim_busy(void) { return busy; }
uint32_t sim_task_runs(const void *task) { return tasks[*((const TCB_t *)task)->pxTopOfStack].runs; }
bool sim_in_task(void) { return in_task; }
bool sim_critical(void) { return critical != 0u; }
BaseType_t xPortIsInsideInterrupt(void) { return (interrupt != 0u) ? pdTRUE : pdFALSE; }

/* ------------------------------------------------------------ switching tasks */

/* The saved stack pointer of a task points at its number. */
static sim_task_t *current(void) { return &tasks[*pxCurrentTCB->pxTopOfStack]; }

static void task_start(void)
{
    sim_task_t *const task = current();
    task->run(task->argument);
    fprintf(stderr, "sim_kernel: task %s returned\n", pcTaskGetName(NULL));
    abort();
}

StackType_t *pxPortInitialiseStack(StackType_t *top, TaskFunction_t run, void *argument)
{
    configASSERT(task_count < TASKS_MAX);
    sim_task_t *const task = &tasks[task_count];
    task->run = run;
    task->argument = argument;
    getcontext(&task->context);
    task->context.uc_stack.ss_sp = malloc(PC_STACK_BYTES);
    task->context.uc_stack.ss_size = PC_STACK_BYTES;
    makecontext(&task->context, task_start, 0);
    /* On the board the registers are saved here. fpu_flags.c reads them: no FPU used. */
    for(uint32_t i = 0u; i < 64u; i++) *--top = 0u;
    top[8] = 0x10u;
    *top = task_count++;
    return top;
}

void vPortYield(void)
{
    if(!in_task || (critical != 0u) || (interrupt != 0u))
    {
        switch_wanted = true;
        return;
    }
    switch_wanted = false;
    sim_task_t *const from = current();
    vTaskSwitchContext();
    sim_task_t *const to = current();
    if(to == from) return;
    to->runs++;
    swapcontext(&from->context, &to->context);
}

/* A task that waits in a loop and yields each time: every round takes a moment. */
void vPortYieldTask(void)
{
    vPortYield();
    if(in_task && (interrupt == 0u)) sim_spend_until(sim_now + 1u);
}

static void switch_if_wanted(void)
{
    if(switch_wanted && in_task && (critical == 0u) && (interrupt == 0u)) vPortYield();
}

static void tick(void)
{
    if(!started) xTickCount++;
    else if(xTaskIncrementTick() != pdFALSE) switch_wanted = true;
}

void vPortEnterCritical(void) { critical++; }

void vPortExitCritical(void)
{
    configASSERT(critical != 0u);
    if(--critical != 0u) return;
    if((late_ticks != 0u) && (interrupt == 0u))
    {
        interrupt++;
        for(; late_ticks != 0u; late_ticks--) tick();
        interrupt--;
    }
    switch_if_wanted();
}

BaseType_t xPortStartScheduler(void)
{
    xTickCount = first_tick;    /* no task waits for a tick yet */
    in_task = true;
    swapcontext(&test_program, &current()->context);
    return pdFALSE;     /* the first sim_run_until() is over */
}

void vPortEndScheduler(void) { abort(); }

/* ----------------------------------------------------------------------- time */

static uint64_t next_event(void)
{
    const uint64_t hw = sim_hw_next();
    if(hw < hw_at) hw_at = hw;
    uint64_t at = (sim_now / TICK_US + 1u) * TICK_US;
    if(hw_at < at) at = hw_at;
    for(uint32_t i = 0u; i < TASKS_MAX; i++)
    {
        if((sleepers[i].wake != NULL) && (sleepers[i].at < at)) at = sleepers[i].at;
    }
    return (at > sim_now) ? at : sim_now + 1u;
}

static void move_to(uint64_t at)
{
    const uint64_t ticks_before = sim_now / TICK_US;
    sim_now = at;
    sim_time_moved();
    interrupt++;
    if(sim_now >= hw_at)
    {
        hw_at = SIM_NEVER;
        sim_hw_run();
    }
    for(uint32_t i = 0u; i < TASKS_MAX; i++)
    {
        if((sleepers[i].wake != NULL) && (sleepers[i].at <= sim_now))
        {
            BaseType_t woken = pdFALSE;
            sleepers[i].at = SIM_NEVER;
            (void)xSemaphoreGiveFromISR(sleepers[i].wake, &woken);
            portYIELD_FROM_ISR(woken);
        }
    }
    for(uint64_t n = sim_now / TICK_US - ticks_before; n != 0u; n--)
    {
        if(critical != 0u) late_ticks++;
        else tick();
    }
    interrupt--;
}

/* The test program goes on, until its next sim_run_until(). */
static void leave_run(bool task_busy)
{
    busy = task_busy;
    in_task = false;
    swapcontext(&current()->context, &test_program);
}

void sim_spend_until(uint64_t us)
{
    while(sim_now < us)
    {
        /* A busy task doesn't keep the test program waiting, unless it holds off interrupts. */
        while(in_task && (critical == 0u) && (interrupt == 0u) && (sim_now >= run_end)) leave_run(true);
        uint64_t at = next_event();
        if(at > us) at = us;
        if((run_end > sim_now) && (at > run_end)) at = run_end;
        move_to(at);
        switch_if_wanted();
    }
}

void sim_sleep_until(uint64_t us)
{
    configASSERT(in_task && (critical == 0u) && (interrupt == 0u));
    if(us <= sim_now) return;
    sleeper_t *free_one = NULL;
    for(uint32_t i = 0u; (i < TASKS_MAX) && (free_one == NULL); i++)
    {
        if(sleepers[i].wake == NULL) free_one = &sleepers[i];
    }
    configASSERT(free_one != NULL);
    free_one->at = us;
    free_one->wake = xSemaphoreCreateBinaryStatic(&free_one->storage);
    while(xSemaphoreTake(free_one->wake, portMAX_DELAY) != pdTRUE) { }
    free_one->wake = NULL;
}

/* All tasks wait. */
void vApplicationIdleHook(void)
{
    if(sim_now >= run_end)
    {
        leave_run(false);
    }
    else
    {
        const uint64_t at = next_event();
        move_to((at < run_end) ? at : run_end);
    }
    switch_if_wanted();     /* the test program can wake a task too */
}

void sim_run_until(uint64_t us)
{
    run_end = us;
    if(!started)
    {
        first_tick = xTickCount;    /* vTaskStartScheduler() clears it */
        started = true;
        vTaskStartScheduler();
        return;
    }
    in_task = true;
    swapcontext(&test_program, &current()->context);
}
