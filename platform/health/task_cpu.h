/*
 * task_cpu.h - processor time of each task, from the cycle counter of the CPU.
 *
 * The board's FreeRTOSConfig.h picks one of two versions with TASK_CPU_DETAIL:
 *   0  one short call when a task stops running. Its time includes the interrupts in it.
 *      For a board whose fast memory is nearly full (ECU).
 *   1  also separates the interrupts, counts the slices and measures how long a task waited
 *      after it became ready. Every interrupt handler and three more places of the scheduler
 *      have to call it (AMS).
 *
 * task_wait_job_cycles() of task_wait.h is here too. Author: Mahad Faisal* (2026)
 */
#ifndef TASK_CPU_H
#define TASK_CPU_H
#include <stdbool.h>
#include <stdint.h>

#ifndef TASK_CPU_DETAIL
#include "FreeRTOSConfig.h"
#endif
#ifndef TASK_CPU_DETAIL
#error "FreeRTOSConfig.h has to set TASK_CPU_DETAIL to 0 or 1"
#endif

#define TASK_CPU_TASKS 16u

typedef struct
{
    const void *task;
    uint64_t cycles;            /* since the start or the last task_cpu_clear() */
    uint32_t longest;           /* most cycles without a break */
#if TASK_CPU_DETAIL
    uint32_t slices;            /* how often it ran */
    uint32_t longest_ready;     /* most cycles from ready to running */
    char name[16];
#endif
} task_cpu_t;

/* traceTASK_SWITCHED_OUT(): also reads the task's FPU flags, fpu_flags.h, so that a
 * scheduler in fast memory makes only one call. top is the task's saved stack pointer. */
void task_cpu_switch_out(const void *task, volatile uint32_t *top);
/* One task. False: it has not run yet. */
bool task_cpu_get(const void *task, task_cpu_t *out);

#if TASK_CPU_DETAIL
/* Before the scheduler starts: starts the cycle counter and the measurement. With
 * TASK_CPU_DETAIL 0 the board starts the counter itself. */
void task_cpu_init(void);
void task_cpu_switch_in(const void *task, const char *name);
void task_cpu_ready(const void *task, const char *name);
/* First and last line of every interrupt handler; also for timeline.h. */
void task_cpu_irq_enter(void);
void task_cpu_irq_exit(void);
void task_cpu_clear(void);
/* Row 0 to TASK_CPU_TASKS - 1, in the order in which the tasks showed up. False: free. */
bool task_cpu_row(uint32_t index, task_cpu_t *out);
uint64_t task_cpu_irq_cycles(void);
/* Times that a task found no free row. */
uint32_t task_cpu_overflow(void);
#endif
#endif
