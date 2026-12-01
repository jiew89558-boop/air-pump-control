#ifndef __PUMP_H
#define __PUMP_H

#include "stm32f10x.h"

void     Pump_Init(void);
void     Pump_Start(uint8_t duty_percent, uint16_t ramp_ms);
void     Pump_Stop(void);
void     Pump_EmergencyStop(void);
void     Pump_SetDuty(uint8_t duty_percent);
void     Pump_Task(void);

uint8_t  Pump_GetDuty(void);
uint8_t  Pump_GetTargetDuty(void);
uint8_t  Pump_IsRunning(void);

#endif /* __PUMP_H */
