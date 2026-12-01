#include "scheduler.h"
#include "board.h"

static SchedulerTask_t s_tasks[SCHEDULER_MAX_TASKS];
static uint8_t s_task_count = 0;

void Scheduler_Init(void)
{
    for (uint8_t i = 0; i < SCHEDULER_MAX_TASKS; i++) {
        s_tasks[i].name = 0;
        s_tasks[i].func = 0;
        s_tasks[i].period_ms = 0;
        s_tasks[i].last_run = 0;
        s_tasks[i].run_count = 0;
        s_tasks[i].late_count = 0;
    }
    s_task_count = 0;
}

uint8_t Scheduler_Register(const char *name, TaskFunc_t func, uint16_t period_ms)
{
    if ((s_task_count >= SCHEDULER_MAX_TASKS) || (func == 0) || (period_ms == 0u)) {
        return 0;
    }

    s_tasks[s_task_count].name      = name;
    s_tasks[s_task_count].func      = func;
    s_tasks[s_task_count].period_ms = period_ms;
    s_tasks[s_task_count].last_run  = Board_GetTick();
    s_tasks[s_task_count].run_count = 0;
    s_tasks[s_task_count].late_count = 0;
    s_task_count++;
    return 1;
}

void Scheduler_Run(void)
{
    uint32_t now = Board_GetTick();

    for (uint8_t i = 0; i < s_task_count; i++) {
        SchedulerTask_t *t = &s_tasks[i];
        uint32_t elapsed = now - t->last_run;

        if (elapsed >= t->period_ms) {
            /* 记录任务延迟: 超过一个周期说明上一轮执行超时或被长时间阻塞 */
            if (elapsed > (uint32_t)t->period_ms * 2u) {
                t->late_count++;
            }
            t->last_run = now;
            t->run_count++;
            t->func();
        }
    }
}

uint32_t Scheduler_GetTick(void)
{
    return Board_GetTick();
}

const SchedulerTask_t *Scheduler_GetTaskTable(uint8_t *count)
{
    if (count) {
        *count = s_task_count;
    }
    return s_tasks;
}
