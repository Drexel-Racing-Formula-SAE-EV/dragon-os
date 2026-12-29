/*
 * sim_kernel.h - the real FreeRTOS kernel on a PC, on simulated time.
 *
 * A board's simulation links third_party/FreeRTOS with sim_kernel.c in place of the port for
 * the Cortex-M7. Every task runs on its own PC stack and exactly one runs at a time. Code takes
 * no time by itself. Time moves on only when all tasks wait, where the simulated hardware says
 * that something takes time (sim_spend_until), and by 1 us with each taskYIELD(). Interrupts and the tick arrive at those
 * points and can switch tasks, so the same inputs always give the same run.
 *
 * Author: Mahad Faisal (2026)
 */
#ifndef SIM_KERNEL_H
#define SIM_KERNEL_H
#include <stdbool.h>
#include <stdint.h>

#define SIM_NEVER UINT64_MAX

/* Simulated microseconds since the board was switched on. Only the test program may set it,
 * and only before the first sim_run_until(). */
extern uint64_t sim_now;

/* ------------------------------------------- what the simulated hardware provides */

/* When the hardware has something to do next. SIM_NEVER: nothing. */
uint64_t sim_hw_next(void);
/* Does what is due at sim_now, as an interrupt: FromISR calls are allowed, and a task that they
 * wake runs afterwards. An interrupt that the board can switch off has to look at
 * sim_critical() itself. */
void sim_hw_run(void);
/* sim_now has changed, for the cycle counter. */
void sim_time_moved(void);

/* ------------------------------------------- for the simulated hardware */

/* The caller is busy until then, like a wait loop. Higher tasks and interrupts run meanwhile. */
void sim_spend_until(uint64_t us);
/* The calling task sleeps until an interrupt at that time wakes it. Others run meanwhile. */
void sim_sleep_until(uint64_t us);
/* True in a task, false in the test program and before the kernel starts. */
bool sim_in_task(void);
/* True inside a critical section. */
bool sim_critical(void);

/* ------------------------------------------- for the test program */

/* The kernel's tick count, before the first sim_run_until(). It counts on from there, also
 * while the board starts up. */
void sim_set_tick(uint32_t tick);
/* Runs the tasks until that time is reached and all of them wait. A task that is busy at that
 * time goes on in the next call. The first call starts the kernel. */
void sim_run_until(uint64_t us);
/* A task was busy when the last sim_run_until() ended. */
bool sim_busy(void);
/* How often a task (its FreeRTOS handle) got the processor. */
uint32_t sim_task_runs(const void *task);
#endif
