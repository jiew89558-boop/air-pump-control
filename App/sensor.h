#ifndef __SENSOR_H
#define __SENSOR_H

#include "stm32f10x.h"
#include "app_types.h"

void    Sensor_Init(void);
void    Sensor_Task(void);

const SensorFrame_t *Sensor_GetFrame(void);
void    Sensor_SetState(uint8_t state);
void    Sensor_SetFault(uint8_t fault);
float   Sensor_GetMinKPa(void);
float   Sensor_GetMaxKPa(void);
void    Sensor_ResetStats(void);

#endif /* __SENSOR_H */
