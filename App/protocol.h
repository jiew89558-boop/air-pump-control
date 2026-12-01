#ifndef __PROTOCOL_H
#define __PROTOCOL_H

#include "stm32f10x.h"
#include "app_types.h"

/* 下行命令 */
#define CMD_PING            0x01u
#define CMD_START           0x10u   /* duty(1) + ramp_ms(2) */
#define CMD_STOP            0x11u
#define CMD_SET_DUTY        0x12u   /* duty(1) */
#define CMD_SET_THRESH      0x13u   /* kpa_x100(2) */
#define CMD_RESET_PROTECT   0x14u
#define CMD_CAL_ZERO        0x15u
#define CMD_CAL_SPAN        0x16u   /* kpa_x100(2) */
#define CMD_GET_DATA        0x20u
#define CMD_START_LOG       0x21u
#define CMD_STOP_LOG        0x22u
#define CMD_EMERGENCY       0xFFu

/* 上行类型 */
#define RSP_ACK             0x81u
#define RSP_DATA            0x90u
#define RSP_EVENT           0xA0u
#define RSP_LOG             0xB0u

/* ACK 结果 */
#define ACK_OK              0x00u
#define ACK_INVALID_CMD     0x01u
#define ACK_PARAM_ERR       0x02u
#define ACK_BUSY            0x03u
#define ACK_PROTECTED       0x04u

void    Protocol_Init(void);
void    Protocol_Task(void);
void    Protocol_RxByteFromISR(uint8_t byte);

void    Protocol_SendData(const SensorFrame_t *frame);
void    Protocol_SendEvent(uint8_t code, uint16_t value);
void    Protocol_SendText(const char *text);

uint8_t Protocol_IsLogging(void);
void    Protocol_SetLogging(uint8_t on);
uint16_t Protocol_GetRxOverflow(void);

#endif /* __PROTOCOL_H */
