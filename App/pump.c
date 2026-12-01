#include "pump.h"
#include "app_config.h"
#include "board.h"

typedef struct {
    uint8_t  running;
    uint8_t  duty;
    uint8_t  target;
    uint16_t ramp_ms;
    uint32_t ramp_start_tick;
    uint32_t boost_start_tick;
} PumpState_t;

static PumpState_t s_pump;

static void pump_enable(uint8_t on)
{
#if PUMP_ENABLE_ACTIVE_HIGH
    GPIO_WriteBit(PUMP_ENABLE_PORT, PUMP_ENABLE_PIN, on ? Bit_SET : Bit_RESET);
#else
    GPIO_WriteBit(PUMP_ENABLE_PORT, PUMP_ENABLE_PIN, on ? Bit_RESET : Bit_SET);
#endif
}

static void pump_apply_duty(uint8_t duty_percent)
{
    uint32_t compare;

    if (duty_percent > PUMP_DUTY_MAX_PERCENT) {
        duty_percent = PUMP_DUTY_MAX_PERCENT;
    }

    compare = ((uint32_t)duty_percent * (PUMP_PWM_ARR + 1u)) / 100u;
    TIM_SetCompare1(TIM2, (uint16_t)compare);
    s_pump.duty = duty_percent;
}

void Pump_Init(void)
{
    GPIO_InitTypeDef gpio;
    TIM_TimeBaseInitTypeDef tim;
    TIM_OCInitTypeDef oc;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);

    /* PA0 -> TIM2_CH1 复用推挽输出 */
    gpio.GPIO_Pin   = PUMP_PWM_PIN;
    gpio.GPIO_Mode  = GPIO_Mode_AF_PP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(PUMP_PWM_PORT, &gpio);

    tim.TIM_Prescaler         = PUMP_PWM_PSC;
    tim.TIM_CounterMode       = TIM_CounterMode_Up;
    tim.TIM_Period            = PUMP_PWM_ARR;
    tim.TIM_ClockDivision     = TIM_CKD_DIV1;
    tim.TIM_RepetitionCounter = 0;
    TIM_TimeBaseInit(TIM2, &tim);

    oc.TIM_OCMode      = TIM_OCMode_PWM1;
    oc.TIM_OutputState = TIM_OutputState_Enable;
    oc.TIM_Pulse       = 0;
    oc.TIM_OCPolarity  = TIM_OCPolarity_High;
    TIM_OC1Init(TIM2, &oc);
    TIM_OC1PreloadConfig(TIM2, TIM_OCPreload_Enable);

    TIM_ARRPreloadConfig(TIM2, ENABLE);
    TIM_Cmd(TIM2, ENABLE);

    s_pump.running         = 0;
    s_pump.duty            = 0;
    s_pump.target          = 0;
    s_pump.ramp_ms         = 0;
    s_pump.ramp_start_tick = 0;
	s_pump.boost_start_tick = 0;

    pump_apply_duty(0);
    pump_enable(0);
}

void Pump_Start(uint8_t duty_percent, uint16_t ramp_ms)
{
    if (duty_percent > PUMP_DUTY_MAX_PERCENT) {
        duty_percent = PUMP_DUTY_MAX_PERCENT;
    }
    if ((duty_percent > 0u) && (duty_percent < PUMP_MIN_START_DUTY)) {
        duty_percent = PUMP_MIN_START_DUTY;
    }

    s_pump.running         = 1;
    s_pump.target          = duty_percent;
    s_pump.ramp_ms         = ramp_ms;
    s_pump.ramp_start_tick = Board_GetTick();
    s_pump.boost_start_tick = Board_GetTick();

    if (duty_percent == 0u) {
        pump_apply_duty(0);
        pump_enable(0);
        return;
    }

    pump_enable(1);
    pump_apply_duty(PUMP_START_BOOST_DUTY);
}

void Pump_Stop(void)
{
    s_pump.running = 0;
    s_pump.target  = 0;
    pump_apply_duty(0);
    pump_enable(0);
}

void Pump_EmergencyStop(void)
{
    /* 直接寄存器操作, 保证任何上下文都能安全执行 */
    TIM_SetCompare1(TIM2, 0);
    pump_enable(0);
    s_pump.running = 0;
    s_pump.duty    = 0;
    s_pump.target  = 0;
}

void Pump_SetDuty(uint8_t duty_percent)
{
    if (duty_percent > PUMP_DUTY_MAX_PERCENT) {
        duty_percent = PUMP_DUTY_MAX_PERCENT;
    }
    if ((duty_percent > 0u) && (duty_percent < PUMP_MIN_START_DUTY)) {
        duty_percent = PUMP_MIN_START_DUTY;
    }

    s_pump.target = duty_percent;
    s_pump.ramp_ms = 0u;

    if (!s_pump.running) {
        return;
    }

    if (duty_percent == 0u) {
        pump_apply_duty(0);
        pump_enable(0);
        return;
    }

    /* 从0增加到非0时，也执行一次启动助力 */
    if (s_pump.duty == 0u) {
        s_pump.boost_start_tick = Board_GetTick();
        pump_enable(1);
        pump_apply_duty(PUMP_START_BOOST_DUTY);
        return;
    }

    pump_enable(1);
    pump_apply_duty(duty_percent);
}

void Pump_Task(void)
{
    uint32_t elapsed;
    uint8_t duty;

    if (!s_pump.running) {
        return;
    }

    /* 启动助力阶段 */
    if ((s_pump.target > 0u) &&
        ((Board_GetTick() - s_pump.boost_start_tick) <
         PUMP_START_BOOST_MS)) {
        pump_enable(1);
        pump_apply_duty(PUMP_START_BOOST_DUTY);
        return;
    }

    /* 手动调节模式 */
    if (s_pump.ramp_ms == 0u) {
        if (s_pump.target == 0u) {
            pump_apply_duty(0);
            pump_enable(0);
        } else {
            pump_enable(1);
            pump_apply_duty(s_pump.target);
        }
        return;
    }

    /* 自动斜坡模式 */
    elapsed = Board_GetTick() - s_pump.ramp_start_tick;

    if (elapsed >= s_pump.ramp_ms) {
        duty = s_pump.target;
    } else {
        uint8_t start_duty = PUMP_MIN_START_DUTY;

        if (s_pump.target < start_duty) {
            start_duty = s_pump.target;
        }

        duty = (uint8_t)(start_duty +
               (((uint32_t)(s_pump.target - start_duty) * elapsed) /
                s_pump.ramp_ms));
    }

    if (duty == 0u) {
        pump_apply_duty(0);
        pump_enable(0);
    } else {
        pump_enable(1);
        pump_apply_duty(duty);
    }
}

uint8_t Pump_GetDuty(void)
{
    return s_pump.duty;
}

uint8_t Pump_GetTargetDuty(void)
{
    return s_pump.target;
}

uint8_t Pump_IsRunning(void)
{
    return s_pump.running;
}
