#ifndef __APP_TYPES_H
#define __APP_TYPES_H

#include "stm32f10x.h"

/* ============================================================
 * 系统状态机
 * ============================================================ */
typedef enum {
    SYS_STATE_INIT = 0,
    SYS_STATE_IDLE,
    SYS_STATE_INFLATING,
    SYS_STATE_HOLD,        /* 停止供气, 压力自然回落 */
    SYS_STATE_ALARM,       /* 超压/急停锁存 */
    SYS_STATE_CALIBRATION
} SysState_t;

/* ============================================================
 * 故障码(按位)
 * ============================================================ */
typedef enum {
    FAULT_NONE           = 0x00,
    FAULT_OVERPRESSURE   = 0x01,
    FAULT_ESTOP          = 0x02,
    FAULT_SENSOR_OPEN    = 0x04,   /* 传感器断线/超量程 */
    FAULT_ADC_TIMEOUT    = 0x08,
    FAULT_PROTOCOL       = 0x10
} FaultCode_t;

/* ============================================================
 * 一次传感器采样(统一单位)
 * ============================================================ */
typedef struct {
    uint32_t tick_ms;          /* 系统时间戳(ms) */
    float    pressure_kpa;     /* 压力: 表压 kPa */
    float    temperature_c;    /* 温度: 摄氏度 */
    float    supply_mv;        /* 供电电压 mV */
    uint16_t pressure_raw;     /* ADC 原始值 */
    uint16_t pressure_mv;      /* ADC 引脚电压 mV */
    uint8_t  duty_percent;     /* 当前 PWM 占空比 */
    uint8_t  state;            /* SysState_t */
    uint8_t  fault;            /* FaultCode_t 位或 */
} SensorFrame_t;

/* ============================================================
 * 按键事件
 * ============================================================ */
typedef enum {
    KEY_EVENT_NONE = 0,
    KEY_EVENT_UP,
    KEY_EVENT_DOWN,
    KEY_EVENT_ENTER,
    KEY_EVENT_BACK,
    KEY_EVENT_BACK_LONG
} KeyEvent_t;

#endif /* __APP_TYPES_H */
