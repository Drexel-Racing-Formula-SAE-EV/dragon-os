/* task_stack_test.c - free stack per task: limits, recovery, a task that isn't there.
 * Author: Mahad Faisal* (2026) */
#include <stdio.h>

#include "check.h"
typedef void *TaskHandle_t;
typedef unsigned long UBaseType_t;
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t task);
#include "platform/health/task_stack.h"

static UBaseType_t left;
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t task) { CHECK(task != NULL); return left; }

int main(void)
{
    int one;
    const TaskHandle_t task = (TaskHandle_t)&one;
    left = 70u; CHECK(task_stack_free(task) == 70u && task_stack_free(NULL) == 0u);
    left = 70000u; CHECK(task_stack_free(task) == UINT16_MAX);

    const task_stack_limit_t limit = { .warn = 64u, .critical = 32u };
    task_stack_state_t s = {0};
    task_stack_note(&s, 0u, 64u, limit); CHECK(s.warn == 0u && s.critical == 0u && s.least == 64u);
    task_stack_note(&s, 3u, 63u, limit); CHECK(s.warn == 8u && s.critical == 0u && s.least == 63u);
    task_stack_note(&s, 31u, 0u, limit); CHECK(s.warn == 0x80000008u && s.critical == 0x80000000u && s.least == 0u);
    task_stack_note(&s, 5u, 900u, limit); CHECK(s.least == 0u);
    task_stack_note(&s, 31u, 100u, limit); CHECK(s.warn == 8u && s.critical == 0u);
    puts("PASS task stack: limits, first and last task, no task");
    return 0;
}
