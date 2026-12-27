/* task_cpu.c - see task_cpu.h. Author: Mahad Faisal* (2026) */
#include "platform/health/task_cpu.h"

#include <stddef.h>
#include <string.h>

#if !defined(TASK_CPU_HOST_TEST)
#include "FreeRTOS.h"
#include "main.h"
#include "platform/health/fpu_flags.h"
#include "platform/health/task_wait.h"
#include "platform/health/timeline.h"
#define CLOCK() DWT->CYCCNT
/* All interrupts, because handlers above the kernel's priority also call in here. */
static inline uint32_t lock(void) { const uint32_t was = __get_PRIMASK(); __disable_irq(); return was; }
static inline void unlock(uint32_t was) { __set_PRIMASK(was); }
#else
/* On a PC the test sets the time. */
__attribute__((weak)) uint32_t task_cpu_test_clock(void) { return 0u; }
#define CLOCK() task_cpu_test_clock()
#define timeline_irq_enter() ((void)0)
#define timeline_irq_exit() ((void)0)
#define fpu_flags_switch_out(task, top) ((void)(task), (void)(top))
static inline uint32_t lock(void) { return 0u; }
static inline void unlock(uint32_t was) { (void)was; }
#endif

static task_cpu_t rows[TASK_CPU_TASKS];
static uint32_t last;           /* cycle counter when the time was last given to someone */

/* The task's row, or the first free one. Rows fill up in order and are never freed. */
static inline task_cpu_t *find(const void *task)
{
    for(uint32_t i = 0u; i < TASK_CPU_TASKS; i++)
    {
        if((rows[i].task == task) || (rows[i].task == NULL)) return &rows[i];
    }
    return NULL;
}

#if !TASK_CPU_DETAIL

void task_cpu_switch_out(const void *task, volatile uint32_t *top)
{
    const uint32_t now = CLOCK();
    const uint32_t ran = now - last;
    last = now;
    task_cpu_t *const row = find(task);
    if(row != NULL)
    {
        /* Before the very first one the counter ran without a task. */
        if(rows[0].task != NULL)
        {
            row->cycles += ran;
            if(ran > row->longest) row->longest = ran;
        }
        row->task = task;
    }
    fpu_flags_switch_out(task, top);
}

uint32_t task_wait_job_cycles(void)
{
#if !defined(TASK_CPU_HOST_TEST)
    task_cpu_t own = {0};
    taskENTER_CRITICAL();
    (void)task_cpu_get(xTaskGetCurrentTaskHandle(), &own);
    const uint32_t cycles = (uint32_t)own.cycles + (CLOCK() - last);
    taskEXIT_CRITICAL();
    return cycles;
#else
    return 0u;
#endif
}

#else

static void start_clock(void)
{
#if !defined(TASK_CPU_HOST_TEST)
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->LAR = 0xC5ACCE55u;     /* the F767 locks the counter after a reset */
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
#endif
}

static uint32_t ready_at[TASK_CPU_TASKS], slice[TASK_CPU_TASKS];
static bool ready_pending[TASK_CPU_TASKS];
static task_cpu_t *current;     /* NULL: no task, or no row for it */
static uint32_t depth;          /* interrupts inside each other */
static uint64_t irq_total;
static uint32_t overflow;
static bool initialized;

static uint32_t number(const task_cpu_t *row) { return (uint32_t)(row - rows); }

static void checkpoint(uint32_t now)
{
    const uint32_t elapsed = now - last;
    last = now;
    if(depth != 0u)
    {
        irq_total += elapsed;
    }
    else if(current != NULL)
    {
        current->cycles += elapsed;
        slice[number(current)] += elapsed;
    }
}

static task_cpu_t *find_or_add(const void *task, const char *name)
{
    task_cpu_t *const row = find(task);
    if(row == NULL)
    {
        overflow++;
    }
    else if(row->task == NULL)
    {
        row->task = task;
        if(name != NULL) strncpy(row->name, name, sizeof(row->name) - 1u);
    }
    return row;
}

void task_cpu_init(void)
{
    const uint32_t was = lock();
    if(!initialized)
    {
        start_clock();
        last = CLOCK();
        initialized = true;
    }
    unlock(was);
}

void task_cpu_switch_in(const void *task, const char *name)
{
    if(!initialized || (task == NULL)) return;
    const uint32_t was = lock(), now = CLOCK();
    checkpoint(now);
    current = find_or_add(task, name);
    if(current != NULL)
    {
        const uint32_t i = number(current);
        if(ready_pending[i])
        {
            const uint32_t waited = now - ready_at[i];
            if(waited > current->longest_ready) current->longest_ready = waited;
            ready_pending[i] = false;
        }
        current->slices++;
        slice[i] = 0u;
    }
    unlock(was);
}

void task_cpu_switch_out(const void *task, volatile uint32_t *top)
{
    if(initialized)
    {
        const uint32_t was = lock();
        checkpoint(CLOCK());
        if((current != NULL) && (slice[number(current)] > current->longest))
        {
            current->longest = slice[number(current)];
        }
        current = NULL;
        unlock(was);
    }
    fpu_flags_switch_out(task, top);
}

void task_cpu_ready(const void *task, const char *name)
{
    if(!initialized || (task == NULL)) return;
    const uint32_t was = lock();
    const task_cpu_t *const row = find_or_add(task, name);
    if((row != NULL) && !ready_pending[number(row)])
    {
        ready_at[number(row)] = CLOCK();
        ready_pending[number(row)] = true;
    }
    unlock(was);
}

void task_cpu_irq_enter(void)
{
    timeline_irq_enter();
    if(!initialized) return;
    const uint32_t was = lock();
    checkpoint(CLOCK());
    depth++;
    unlock(was);
}

void task_cpu_irq_exit(void)
{
    if(initialized)
    {
        const uint32_t was = lock();
        checkpoint(CLOCK());
        if(depth != 0u) depth--;
        unlock(was);
    }
    timeline_irq_exit();
}

void task_cpu_clear(void)
{
    const uint32_t was = lock();
    for(uint32_t i = 0u; i < TASK_CPU_TASKS; i++)
    {
        rows[i].cycles = 0u;
        rows[i].slices = rows[i].longest = rows[i].longest_ready = 0u;
        ready_pending[i] = false;
        slice[i] = 0u;
    }
    if(current != NULL) current->slices = 1u;
    irq_total = 0u;
    overflow = 0u;
    last = CLOCK();             /* others use the counter too, so it is never set to 0 */
    unlock(was);
}

bool task_cpu_row(uint32_t index, task_cpu_t *out)
{
    if((index >= TASK_CPU_TASKS) || (out == NULL)) return false;
    const uint32_t was = lock();
    if(initialized) checkpoint(CLOCK());
    *out = rows[index];
    unlock(was);
    return out->task != NULL;
}

uint64_t task_cpu_irq_cycles(void)
{
    const uint32_t was = lock();
    if(initialized) checkpoint(CLOCK());
    const uint64_t total = irq_total;
    unlock(was);
    return total;
}

uint32_t task_cpu_overflow(void) { return overflow; }

#if !defined(TASK_CPU_HOST_TEST)
uint32_t task_wait_job_cycles(void)
{
    uint32_t cycles = 0u;
    const uint32_t was = lock();
    if(initialized && (current != NULL))
    {
        checkpoint(CLOCK());
        cycles = (uint32_t)current->cycles;
    }
    unlock(was);
    return cycles;
}
#endif
#endif

bool task_cpu_get(const void *task, task_cpu_t *out)
{
    const task_cpu_t *const row = (task != NULL) ? find(task) : NULL;
    if((row == NULL) || (row->task == NULL)) return false;
#if TASK_CPU_DETAIL
    return task_cpu_row(number(row), out);
#else
    *out = *row;
    return true;
#endif
}
