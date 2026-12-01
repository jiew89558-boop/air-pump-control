#ifndef __BOARD_H
#define __BOARD_H

#include "stm32f10x.h"
#include "app_types.h"

void       Board_Init(void);
uint32_t   Board_GetTick(void);
void       Board_TickISR(void);

void       Board_LedSet(uint8_t on);
void       Board_LedToggle(void);

void       Board_BuzzerSet(uint8_t on);
void       Board_BuzzerPattern(uint8_t pattern);  /* 0=off 1=on 2=slow 3=fast */
void       Board_BuzzerTask(void);

uint8_t    Board_IsEstopLatched(void);
void       Board_ClearEstop(void);

KeyEvent_t Board_KeyScan(void);

#endif /* __BOARD_H */
