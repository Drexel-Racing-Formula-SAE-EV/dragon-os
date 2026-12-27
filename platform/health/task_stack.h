/*
 * task_stack.h - how much of its stack a task never used, and which tasks are close to the end.
 * Author: Mahad Faisal* (2026)
 *
 * In words of 4 bytes. FreeRTOS counts the bytes that still hold the fill pattern, up to 0.1 ms
 * for a large stack. What a low stack leads to stays with the board; a real overflow stops
 * either board through FreeRTOS's own check.
 */
#ifndef TASK_STACK_H
#define TASK_STACK_H
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

typedef struct { uint16_t warn, critical; } task_stack_limit_t;     /* low is below it */

typedef struct
{
    uint32_t warn, critical;    /* a bit for each task, in the order of the board's table */
    uint32_t seen;
    uint16_t least;             /* of the tasks seen */
} task_stack_state_t;

/* 0 for a task that is not there. */
static inline uint16_t task_stack_free(TaskHandle_t task)
{
    const uint32_t words = (task == NULL) ? 0u : (uint32_t)uxTaskGetStackHighWaterMark(task);
    return (words > UINT16_MAX) ? UINT16_MAX : (uint16_t)words;
}

/* Task number i of up to 32. Start with all zero. A task that is not there counts as fine. */
static inline void task_stack_note(task_stack_state_t *s, uint8_t i, uint16_t free_words, task_stack_limit_t limit)
{
    const uint32_t bit = 1uL << i;
    s->warn = (free_words < limit.warn) ? (s->warn | bit) : (s->warn & ~bit);
    s->critical = (free_words < limit.critical) ? (s->critical | bit) : (s->critical & ~bit);
    if((s->seen == 0u) || (free_words < s->least)) s->least = free_words;
    s->seen |= bit;
}
#endif
