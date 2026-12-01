#include "board.h"
#include "app_config.h"

/* ============================================================
 * 全局时间基准
 * 使用 TIM4 产生 1ms 中断, 不占用 SysTick
 * 这样江协 Delay.c 里的 Delay_us/Delay_ms 仍可正常使用
 * ============================================================ */
static volatile uint32_t s_tick_ms = 0;

void Board_TickISR(void)
{
    s_tick_ms++;
}

uint32_t Board_GetTick(void)
{
    return s_tick_ms;
}

/* ============================================================
 * LED
 * ============================================================ */
static void led_write(uint8_t on)
{
#if STATUS_LED_ACTIVE_LOW
    GPIO_WriteBit(STATUS_LED_PORT, STATUS_LED_PIN, on ? Bit_RESET : Bit_SET);
#else
    GPIO_WriteBit(STATUS_LED_PORT, STATUS_LED_PIN, on ? Bit_SET : Bit_RESET);
#endif
}

void Board_LedSet(uint8_t on)
{
    led_write(on ? 1 : 0);
}

void Board_LedToggle(void)
{
    uint8_t level = GPIO_ReadOutputDataBit(STATUS_LED_PORT, STATUS_LED_PIN);
    GPIO_WriteBit(STATUS_LED_PORT, STATUS_LED_PIN, level ? Bit_RESET : Bit_SET);
}

/* ============================================================
 * 蜂鸣器(有源蜂鸣器, 高电平响)
 * 若是无源蜂鸣器, 请改用 PWM 驱动
 * ============================================================ */
static uint8_t s_buzzer_pattern = 0;
static uint8_t s_buzzer_level = 0;

void Board_BuzzerSet(uint8_t on)
{
    s_buzzer_level = on ? 1 : 0;
    GPIO_WriteBit(BUZZER_PORT, BUZZER_PIN, on ? Bit_SET : Bit_RESET);
}

void Board_BuzzerPattern(uint8_t pattern)
{
    s_buzzer_pattern = pattern;
}

void Board_BuzzerTask(void)
{
    uint32_t now = Board_GetTick();

    switch (s_buzzer_pattern) {
    case 0:
        if (s_buzzer_level) Board_BuzzerSet(0);
        break;
    case 1:
        if (!s_buzzer_level) Board_BuzzerSet(1);
        break;
    case 2:
        Board_BuzzerSet((now / 500u) & 1u);
        break;
    case 3:
        Board_BuzzerSet((now / 100u) & 1u);
        break;
    default:
        Board_BuzzerSet(0);
        break;
    }
}

/* ============================================================
 * 急停(PA3, 按下接地, 下降沿触发)
 * 中断里只做寄存器级动作和置标志, 不调用任何阻塞函数
 * ============================================================ */
static volatile uint8_t s_estop_latched = 0;

uint8_t Board_IsEstopLatched(void)
{
    return s_estop_latched;
}

void Board_ClearEstop(void)
{
    s_estop_latched = 0;
}

void EXTI3_IRQHandler(void)
{
    if (EXTI_GetITStatus(EXTI_Line3) != RESET) {
        EXTI_ClearITPendingBit(EXTI_Line3);

        /* 立即关断气泵, 只做硬件级操作 */
        TIM_SetCompare1(TIM2, 0);
#if PUMP_ENABLE_ACTIVE_HIGH
        GPIO_ResetBits(PUMP_ENABLE_PORT, PUMP_ENABLE_PIN);
#else
        GPIO_SetBits(PUMP_ENABLE_PORT, PUMP_ENABLE_PIN);
#endif
        s_estop_latched = 1;
    }
}

void TIM4_IRQHandler(void)
{
    if (TIM_GetITStatus(TIM4, TIM_IT_Update) != RESET) {
        TIM_ClearITPendingBit(TIM4, TIM_IT_Update);
        Board_TickISR();
    }
}

/* ============================================================
 * 按键扫描
 * 在 UI 任务里每 50ms 调用一次
 * 返回一次按下事件, 长按 BACK 返回 KEY_EVENT_BACK_LONG
 * ============================================================ */
typedef struct {
    GPIO_TypeDef *port;
    uint16_t      pin;
    uint8_t       stable;      /* 1=释放, 0=按下 */
    uint8_t       last_raw;
    uint8_t       long_reported;
    uint32_t      press_tick;
    KeyEvent_t    event;
} KeyState_t;

static KeyState_t s_keys[4] = {
    { KEY_UP_PORT,    KEY_UP_PIN,    1, 1, 0, 0, KEY_EVENT_UP },
    { KEY_DOWN_PORT,  KEY_DOWN_PIN,  1, 1, 0, 0, KEY_EVENT_DOWN },
    { KEY_ENTER_PORT, KEY_ENTER_PIN, 1, 1, 0, 0, KEY_EVENT_ENTER },
    { KEY_BACK_PORT,  KEY_BACK_PIN,  1, 1, 0, 0, KEY_EVENT_BACK },
};

KeyEvent_t Board_KeyScan(void)
{
    uint32_t now = Board_GetTick();

    for (uint8_t i = 0; i < 4u; i++) {
        KeyState_t *k = &s_keys[i];
        uint8_t raw = (GPIO_ReadInputDataBit(k->port, k->pin) == Bit_RESET) ? 0u : 1u;

        if (raw != k->last_raw) {
            k->last_raw = raw;
            continue;  /* 两次采样一致才认为有效, 天然 20~50ms 消抖 */
        }

        if (raw != k->stable) {
            k->stable = raw;
            if (raw == 0u) {
                k->press_tick = now;
                k->long_reported = 0;
                return k->event;
            }
        }

        if ((k->event == KEY_EVENT_BACK) && (k->stable == 0u) && (k->long_reported == 0u)
            && ((now - k->press_tick) >= 2000u)) {
            k->long_reported = 1;
            return KEY_EVENT_BACK_LONG;
        }
    }

    return KEY_EVENT_NONE;
}

/* ============================================================
 * 初始化
 * ============================================================ */
static void board_gpio_init(void)
{
    GPIO_InitTypeDef gpio;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB |
                           RCC_APB2Periph_GPIOC | RCC_APB2Periph_AFIO, ENABLE);

    /* 状态 LED */
    gpio.GPIO_Pin   = STATUS_LED_PIN;
    gpio.GPIO_Mode  = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(STATUS_LED_PORT, &gpio);
    led_write(0);

    /* 蜂鸣器 */
    gpio.GPIO_Pin  = BUZZER_PIN;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(BUZZER_PORT, &gpio);
    Board_BuzzerSet(0);

    /* 气泵使能 */
    gpio.GPIO_Pin  = PUMP_ENABLE_PIN;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(PUMP_ENABLE_PORT, &gpio);
#if PUMP_ENABLE_ACTIVE_HIGH
    GPIO_ResetBits(PUMP_ENABLE_PORT, PUMP_ENABLE_PIN);
#else
    GPIO_SetBits(PUMP_ENABLE_PORT, PUMP_ENABLE_PIN);
#endif

    /* 四个按键: 上拉输入, 按下为低 */
    gpio.GPIO_Pin  = KEY_UP_PIN | KEY_DOWN_PIN | KEY_ENTER_PIN | KEY_BACK_PIN;
    gpio.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(GPIOB, &gpio);

    /* 急停输入: 上拉 + 下降沿中断 */
    gpio.GPIO_Pin  = ESTOP_PIN;
    gpio.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(ESTOP_PORT, &gpio);
}

static void board_exti_init(void)
{
    EXTI_InitTypeDef exti;
    NVIC_InitTypeDef nvic;

    GPIO_EXTILineConfig(GPIO_PortSourceGPIOA, GPIO_PinSource3);

    exti.EXTI_Line    = EXTI_Line3;
    exti.EXTI_Mode    = EXTI_Mode_Interrupt;
    exti.EXTI_Trigger = EXTI_Trigger_Falling;
    exti.EXTI_LineCmd = ENABLE;
    EXTI_Init(&exti);

    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);

    nvic.NVIC_IRQChannel                   = EXTI3_IRQn;
    nvic.NVIC_IRQChannelPreemptionPriority = 1;
    nvic.NVIC_IRQChannelSubPriority        = 0;
    nvic.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Init(&nvic);
}

static void board_tick_timer_init(void)
{
    TIM_TimeBaseInitTypeDef tim;
    NVIC_InitTypeDef nvic;

    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM4, ENABLE);

    tim.TIM_Prescaler         = 72u - 1u;   /* 72MHz -> 1MHz */
    tim.TIM_CounterMode       = TIM_CounterMode_Up;
    tim.TIM_Period            = 1000u - 1u; /* 1ms */
    tim.TIM_ClockDivision     = TIM_CKD_DIV1;
    tim.TIM_RepetitionCounter = 0;
    TIM_TimeBaseInit(TIM4, &tim);

    TIM_ClearITPendingBit(TIM4, TIM_IT_Update);
    TIM_ITConfig(TIM4, TIM_IT_Update, ENABLE);
    TIM_Cmd(TIM4, ENABLE);

    nvic.NVIC_IRQChannel                   = TIM4_IRQn;
    nvic.NVIC_IRQChannelPreemptionPriority = 2;
    nvic.NVIC_IRQChannelSubPriority        = 0;
    nvic.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Init(&nvic);
}

void Board_Init(void)
{
    board_gpio_init();
    board_exti_init();
    board_tick_timer_init();
    s_tick_ms = 0;
    s_estop_latched = 0;
}
