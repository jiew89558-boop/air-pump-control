#ifndef __CONTROL_H
#define __CONTROL_H

#include "stm32f10x.h"
#include "app_types.h"

void        Control_Init(void);
void        Control_Task(void);

void        Control_Start(uint8_t duty_percent, uint16_t ramp_ms);
void        Control_Stop(void);
void        Control_SetDuty(uint8_t duty_percent);
void        Control_EmergencyStop(void);
void        Control_ResetProtect(void);

void        Control_SetThreshold(float kpa);
float       Control_GetThreshold(void);
SysState_t  Control_GetState(void);
uint8_t     Control_IsProtected(void);
uint8_t     Control_GetFault(void);
const char *Control_GetStateString(void);

#endif /* __CONTROL_H */
