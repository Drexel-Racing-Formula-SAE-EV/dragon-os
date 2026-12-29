/* The simulated time of sim/kernel, with the real kernel and four small tasks.
 * Author: Mahad Faisal (2026) */
#include "sim/kernel/sim_kernel.h"

#include <stdio.h>
#include <stdlib.h>

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#define CHECK(x) do { if(!(x)) { printf("FAIL line %d: %s (at %llu us)\n", __LINE__, #x, \
                                        (unsigned long long)sim_now); exit(1); } } while(0)
#define START 0xFFFFFFFAu   /* the tick overflows after 6 ms */
#define STACK 256u
#define TASK(name, priority) do { static StackType_t stack[STACK]; static StaticTask_t memory; \
    name = xTaskCreateStatic(name##_fn, #name, STACK, NULL, (priority), stack, &memory); } while(0)

static TaskHandle_t sampler, waiter, worker, idler;
static SemaphoreHandle_t mutex;
static uint32_t samples, interrupts, rounds;
static uint64_t sample_at[64], woken_at, got_mutex_at;
static uint64_t next_interrupt = 2300u;

uint64_t sim_hw_next(void) { return next_interrupt; }
void sim_time_moved(void) { }
void sim_hw_run(void)
{
    BaseType_t woken = pdFALSE;
    if(sim_now < next_interrupt) return;
    CHECK(xPortIsInsideInterrupt());
    interrupts++;
    next_interrupt = SIM_NEVER;
    vTaskNotifyGiveFromISR(waiter, &woken);
    portYIELD_FROM_ISR(woken);
}

/* Highest: every 2 ms, whatever the others do. */
static void sampler_fn(void *arg)
{
    (void)arg;
    TickType_t last = xTaskGetTickCount();
    for(;;)
    {
        if(samples < 64u) sample_at[samples] = sim_now;
        samples++;
        (void)xTaskDelayUntil(&last, 2u);
    }
}

/* Waits for the interrupt, then for the mutex that the slow worker has. */
static void waiter_fn(void *arg)
{
    (void)arg;
    CHECK(ulTaskNotifyTake(pdTRUE, portMAX_DELAY) == 1u);
    woken_at = sim_now;
    CHECK(xSemaphoreTake(mutex, portMAX_DELAY) == pdTRUE);
    got_mutex_at = sim_now;
    CHECK(xSemaphoreGive(mutex) == pdTRUE);
    vTaskSuspend(NULL);
}

static void worker_fn(void *arg)
{
    (void)arg;
    CHECK(xSemaphoreTake(mutex, 0u) == pdTRUE);
    sim_spend_until(5500u);     /* 5.5 ms of work, interrupted by the others */
    CHECK(sim_now == 5500u);
    CHECK(xSemaphoreGive(mutex) == pdTRUE);

    /* The ticks at 8 and 9 ms come during a critical section and are not lost. */
    sim_spend_until(7500u);
    const TickType_t before = xTaskGetTickCount();
    const uint32_t samples_before = samples;
    taskENTER_CRITICAL();
    sim_spend_until(9500u);
    CHECK(xTaskGetTickCount() == before);
    CHECK(samples == samples_before);
    taskEXIT_CRITICAL();
    CHECK((TickType_t)(xTaskGetTickCount() - before) == 2u);
    CHECK(samples == samples_before + 1u);

    sim_sleep_until(12345u);
    CHECK(sim_now == 12345u);
    /* A loop that only yields takes time, so it ends. */
    while(sim_now < 14000u) { rounds++; taskYIELD(); }
    vTaskSuspend(NULL);
}

static void idler_fn(void *arg)
{
    (void)arg;
    for(;;) vTaskDelay(1u);
}

int main(void)
{
    static StaticSemaphore_t memory;
    mutex = xSemaphoreCreateMutexStatic(&memory);
    TASK(sampler, 5);
    TASK(waiter, 4);
    TASK(idler, 2);     /* above the worker, below the waiter */
    TASK(worker, 1);
    sim_set_tick(START);
    CHECK(!sim_in_task());

    sim_run_until(500u);
    CHECK((sim_now == 500u) && (samples == 1u) && sim_busy());  /* also while the worker is busy */
    sim_run_until(20000u);
    CHECK((sim_now == 20000u) && !sim_in_task() && !sim_busy());
    CHECK(xTaskGetTickCount() == START + 20u);
    CHECK((interrupts == 1u) && (woken_at == 2300u) && (got_mutex_at == 5500u));
    CHECK(samples == 11u);
    for(uint32_t i = 0u; i < samples; i++)
    {
        CHECK(sample_at[i] == ((i == 4u) ? 9500u : i * 2000u));     /* one held off by the worker */
    }
    CHECK((rounds > 1000u) && (rounds < 2000u));

    sim_run_until(30000u);
    CHECK(samples == 16u);
    puts("PASS sim_kernel: preemption, interrupts, mutex, late ticks, tick overflow");
    return 0;
}
