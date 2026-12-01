#ifndef __APP_CONFIG_H
#define __APP_CONFIG_H

#include "stm32f10x.h"

/* ============================================================
 * 应用层总配置
 * 所有引脚、周期、阈值、标定参数集中在这里, 换硬件只改本文件
 * ============================================================ */

#define APP_VERSION_STRING      "BalloonPump v1.1"
#define APP_TICK_HZ             1000u

/* ---------------- 气泵 PWM: PA0 / TIM2_CH1 ---------------- */
#define PUMP_PWM_PORT           GPIOA
#define PUMP_PWM_PIN            GPIO_Pin_0

/* 气泵使能(可选): PB13, 不需要就保持宏, 初始化后置高即可 */
#define PUMP_ENABLE_PORT        GPIOB
#define PUMP_ENABLE_PIN         GPIO_Pin_13
#define PUMP_ENABLE_ACTIVE_HIGH 1

/* ---------------- 压力变送器 HDP500: PA4 / ADC1_IN4 ----------------
 * HDP500: 24V DC 供电, 0~5V 输出, 0~20kPa 量程
 * 0~5V 经 2:1 分压后进入 PA4, 对应 0~2.5V, 不会超过 ADC 的 3.3V 上限
 * ------------------------------------------------------------------ */
#define PRESSURE_ADC_PORT       GPIOA
#define PRESSURE_ADC_PIN        GPIO_Pin_4
#define PRESSURE_ADC_CHANNEL    ADC_Channel_4

/* ---------------- OLED 软件 I2C: PB8=SCL, PB9=SDA ---------------- */
#define OLED_SCL_PORT           GPIOB
#define OLED_SCL_PIN            GPIO_Pin_8
#define OLED_SDA_PORT           GPIOB
#define OLED_SDA_PIN            GPIO_Pin_9

/* ---------------- 四按键: 江协常见 KEY1~KEY4 接法 ---------------- */
#define KEY_UP_PORT             GPIOB
#define KEY_UP_PIN              GPIO_Pin_1
#define KEY_DOWN_PORT           GPIOB
#define KEY_DOWN_PIN            GPIO_Pin_11
#define KEY_ENTER_PORT          GPIOB
#define KEY_ENTER_PIN           GPIO_Pin_10
#define KEY_BACK_PORT           GPIOB
#define KEY_BACK_PIN            GPIO_Pin_0

/* ---------------- 急停输入: PA3, 按下接地, 下降沿中断 ---------------- */
#define ESTOP_PORT              GPIOA
#define ESTOP_PIN               GPIO_Pin_3

/* ---------------- 蜂鸣器: PB12 ---------------- */
#define BUZZER_PORT             GPIOB
#define BUZZER_PIN              GPIO_Pin_12

/* ---------------- 状态 LED: 江协核心板板载 LED1(PA1, 低电平点亮) ---------------- */
#define STATUS_LED_PORT         GPIOA
#define STATUS_LED_PIN          GPIO_Pin_1
#define STATUS_LED_ACTIVE_LOW   1

/* ============================================================
 * 任务周期
 * ============================================================ */
#define TASK_PERIOD_PRESSURE_MS 10u
#define TASK_PERIOD_PUMP_MS     10u
#define TASK_PERIOD_SENSOR_MS   20u
#define TASK_PERIOD_CONTROL_MS  20u
#define TASK_PERIOD_PROTOCOL_MS 20u
#define TASK_PERIOD_UI_MS       50u
#define TASK_PERIOD_MONITOR_MS  1000u

/* ============================================================
 * 气泵参数
 * ============================================================ */
#define PUMP_PWM_ARR            999u    /* 1kHz: 72MHz/(71+1)/(999+1) */
#define PUMP_PWM_PSC            71u
#define PUMP_DUTY_MAX_PERCENT   100u
#define PUMP_DEFAULT_DUTY       60u
#define PUMP_START_BOOST_DUTY  55u
#define PUMP_START_BOOST_MS    120u
#define PUMP_DEFAULT_RAMP_MS    0u
#define PUMP_MIN_START_DUTY     55u    /* 实测低于 55% 时气泵不能可靠启动/维持转动 */

/* ============================================================
 * 压力传感器与标定
 *
 * 适配 HDP500: 0~5V 输出, 0~20kPa 表压, 经过 2:1 分压后接 PA4
 *  传感器 0V -> ADC 引脚 0mV    -> 0kPa
 *  传感器 5V -> ADC 引脚 2500mV -> 20kPa
 * 换传感器时只需要改 V0/V1/P0/P1 四个值
 * ============================================================ */
#define PRESSURE_ADC_VREF_MV    3300.0f
#define PRESSURE_ADC_FULL_SCALE 4095.0f
#define PRESSURE_DIVIDER_RATIO  2.0f    /* 仅作接线说明, 实际换算已体现在 V0/V1 */
#define PRESSURE_ADC_V0_MV      0.0f    /* 0kPa 时 ADC 引脚电压(mV) */
#define PRESSURE_ADC_V1_MV      2500.0f /* 20kPa 时 ADC 引脚电压(mV) */
#define PRESSURE_P0_KPA         0.0f
#define PRESSURE_P1_KPA         20.0f
#define PRESSURE_FILTER_SIZE    8u
#define PRESSURE_ADC_MAX_VALID_RAW 3400u
#define PRESSURE_VALID_MIN_KPA    (-0.5f)
#define PRESSURE_VALID_MAX_KPA    21.0f
#define PRESSURE_INVALID_KPA    (-99.0f)

/* ============================================================
 * 超压保护参数(表压, kPa)
 * ============================================================ */
#define PROTECT_SOFT_LIMIT_KPA  4.0f    /* 软阈值: 连续超限才停机 */
#define PROTECT_HARD_LIMIT_KPA  5.0f    /* 硬阈值: 立即停机 */
#define PROTECT_STARTUP_BLANK_MS 3000u /* 启动屏蔽时间, 躲开气球初始膨胀峰值 */
#define PROTECT_STARTUP_HARD_LIMIT_KPA 8.0f /* 启动阶段安全上限, 避开气球起始峰值 */
#define PROTECT_CONFIRM_COUNT   3u      /* 连续超限确认次数 */
#define PROTECT_STUCK_TIMEOUT_MS 2000u  /* 启动后持续无压力才判传感器/气路异常 */

/* ============================================================
 * 串口协议
 * ============================================================ */
#define PROTO_UART              USART1
#define PROTO_UART_BAUDRATE     115200u
#define PROTO_RX_BUFFER_SIZE    128u
#define PROTO_TX_BUFFER_SIZE    256u
#define PROTO_HEADER1           0xAAu
#define PROTO_HEADER2           0x55u
#define PROTO_MAX_PAYLOAD       64u
#define PROTO_LOG_PERIOD_MS     20u

/* ============================================================
 * 内部温度与供电电压(利用 STM32 内部通道做辅助监测)
 * ============================================================ */
#define INTERNAL_TEMP_V25_MV    1430.0f
#define INTERNAL_TEMP_SLOPE_MV  4.3f
#define INTERNAL_VREF_MV        1200.0f

#endif /* __APP_CONFIG_H */
