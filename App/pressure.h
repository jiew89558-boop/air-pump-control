#ifndef __PRESSURE_H
#define __PRESSURE_H

#include "stm32f10x.h"

void    Pressure_Init(void);
void    Pressure_Task(void);

float   Pressure_GetKPa(void);
uint16_t Pressure_GetRaw(void);
uint16_t Pressure_GetMv(void);
uint8_t Pressure_IsValid(void);

/* 双点标定: 零点标定请在气球未充气、传感器接大气时执行 */
void    Pressure_CalibrateZero(void);
void    Pressure_CalibrateSpan(float known_kpa);

/* 供 sensor.c 读取内部温度/Vref 通道 */
uint16_t Pressure_AdcReadChannel(uint8_t adc_channel);

#endif /* __PRESSURE_H */
