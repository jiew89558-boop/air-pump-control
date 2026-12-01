#ifndef __SCHEDULER_H
#define __SCHEDULER_H

#include "stm32f10x.h"

#define SCHEDULER_MAX_TASKS 8u

typedef void (*TaskFunc_t)(void);

typedef struct {
    const char *name;
    TaskFunc_t  func;
    uint16_t    period_ms;
    uint32_t    last_run;
    uint32_t    run_count;
    uint32_t    late_count;
} SchedulerTask_t;

void Scheduler_Init(void);
uint8_t Scheduler_Register(const char *name, TaskFunc_t func, uint16_t period_ms);
void Scheduler_Run(void);
uint32_t Scheduler_GetTick(void);

const SchedulerTask_t *Scheduler_GetTaskTable(uint8_t *count);

#endif /* __SCHEDULER_H */
