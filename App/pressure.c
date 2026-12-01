#include "pressure.h"
#include "app_config.h"

#define PRESSURE_OVERSAMPLE 16u

typedef struct {
    float    v0_mv;
    float    v1_mv;
    float    p0_kpa;
    float    p1_kpa;
    float    filtered_kpa;
    uint16_t raw;
    uint16_t mv;
    uint8_t  valid;
    uint8_t  index;
	uint8_t filter_count;
    float    buffer[PRESSURE_FILTER_SIZE];
} PressureState_t;

static PressureState_t s_press;

uint16_t Pressure_AdcReadChannel(uint8_t adc_channel)
{
    ADC_ClearFlag(ADC1, ADC_FLAG_EOC);
	ADC_RegularChannelConfig(ADC1, adc_channel, 1, ADC_SampleTime_55Cycles5);
    ADC_SoftwareStartConvCmd(ADC1, ENABLE);

    uint32_t guard = 100000u;
    while ((ADC_GetFlagStatus(ADC1, ADC_FLAG_EOC) == RESET) && (guard > 0u)) {
        guard--;
    }

    if (guard == 0u) {
        return 0xFFFFu;
    }

    return (uint16_t)ADC_GetConversionValue(ADC1);
}

static uint16_t pressure_read_oversampled(void)
{
    uint32_t sum = 0;
    uint8_t  valid = 0;

    for (uint8_t i = 0; i < PRESSURE_OVERSAMPLE; i++) {
        uint16_t v = Pressure_AdcReadChannel(PRESSURE_ADC_CHANNEL);
        if (v != 0xFFFFu) {
            sum += v;
            valid++;
        }
    }

    if (valid == 0u) {
        return 0xFFFFu;
    }
    return (uint16_t)(sum / valid);
}

static float pressure_filter(float value)
{
    float sum = 0.0f;

    if (s_press.filter_count == 0u) {
		for (uint8_t i = 0; i < PRESSURE_FILTER_SIZE; i++) {
        s_press.buffer[i] = value;
		}
		s_press.filter_count = PRESSURE_FILTER_SIZE;
		s_press.index = 0;
		return value;
	}
	
	s_press.buffer[s_press.index] = value;
    s_press.index = (uint8_t)((s_press.index + 1u) % PRESSURE_FILTER_SIZE);

    for (uint8_t i = 0; i < PRESSURE_FILTER_SIZE; i++) {
        sum += s_press.buffer[i];
    }
    return sum / (float)PRESSURE_FILTER_SIZE;
}

void Pressure_Init(void)
{
    GPIO_InitTypeDef gpio;
    ADC_InitTypeDef adc;
	s_press.filter_count = 0;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_ADC1, ENABLE);
    RCC_ADCCLKConfig(RCC_PCLK2_Div6);   /* 72MHz/6 = 12MHz */

    gpio.GPIO_Pin  = PRESSURE_ADC_PIN;
    gpio.GPIO_Mode = GPIO_Mode_AIN;
    GPIO_Init(PRESSURE_ADC_PORT, &gpio);

    adc.ADC_Mode               = ADC_Mode_Independent;
    adc.ADC_ScanConvMode       = DISABLE;
    adc.ADC_ContinuousConvMode = DISABLE;
    adc.ADC_ExternalTrigConv   = ADC_ExternalTrigConv_None;
    adc.ADC_DataAlign          = ADC_DataAlign_Right;
    adc.ADC_NbrOfChannel       = 1;
    ADC_Init(ADC1, &adc);

    ADC_TempSensorVrefintCmd(ENABLE);
    ADC_Cmd(ADC1, ENABLE);

    ADC_ResetCalibration(ADC1);
    while (ADC_GetResetCalibrationStatus(ADC1) == SET);
    ADC_StartCalibration(ADC1);
    while (ADC_GetCalibrationStatus(ADC1) == SET);

    s_press.v0_mv = PRESSURE_ADC_V0_MV;
    s_press.v1_mv = PRESSURE_ADC_V1_MV;
    s_press.p0_kpa = PRESSURE_P0_KPA;
    s_press.p1_kpa = PRESSURE_P1_KPA;
    s_press.filtered_kpa = PRESSURE_INVALID_KPA;
    s_press.raw = 0;
    s_press.mv = 0;
    s_press.valid = 0;
    s_press.index = 0;

    for (uint8_t i = 0; i < PRESSURE_FILTER_SIZE; i++) {
        s_press.buffer[i] = 0.0f;
    }
}

void Pressure_Task(void)
{
    uint16_t raw = pressure_read_oversampled();

    if (raw == 0xFFFFu) {
        s_press.valid = 0;
		s_press.filter_count = 0;
        return;
    }

    s_press.raw = raw;
    s_press.mv = (uint16_t)(((float)raw * PRESSURE_ADC_VREF_MV) / PRESSURE_ADC_FULL_SCALE);

    /* v0_mv / v1_mv 已经折算为 ADC 引脚上的电压, 分压比在标定值里体现 */
    float kpa;

    if ((s_press.v1_mv - s_press.v0_mv) < 1.0f) {
        s_press.valid = 0;
		s_press.filter_count = 0;
        return;
    }

    kpa = s_press.p0_kpa
        + ((float)s_press.mv - s_press.v0_mv)
        * (s_press.p1_kpa - s_press.p0_kpa)
        / (s_press.v1_mv - s_press.v0_mv);

    /* HDP500 在 0kPa 时输出 0V, 所以 raw==0 是合法值, 不能当故障;
     * 只有明显超量程才判为异常。断线检测交给 control.c 的"压力不变化"逻辑。 */
    
	if ((raw >= PRESSURE_ADC_MAX_VALID_RAW) ||
    !((kpa >= PRESSURE_VALID_MIN_KPA) &&
      (kpa <= PRESSURE_VALID_MAX_KPA))) {

    s_press.valid = 0;
    s_press.filter_count = 0;
    return;
	}

    s_press.filtered_kpa = pressure_filter(kpa);
    s_press.valid = 1;
}

float Pressure_GetKPa(void)
{
    return s_press.valid ? s_press.filtered_kpa : PRESSURE_INVALID_KPA;
}

uint16_t Pressure_GetRaw(void)
{
    return s_press.raw;
}

uint16_t Pressure_GetMv(void)
{
    return s_press.mv;
}

uint8_t Pressure_IsValid(void)
{
    return s_press.valid;
}

void Pressure_CalibrateZero(void)
{
    /* 以当前采样值作为 0kPa 对应电压(ADC 引脚电压) */
    s_press.v0_mv = (float)s_press.mv;
}

void Pressure_CalibrateSpan(float known_kpa)
{
    /* 以当前采样值作为已知压力点, 反推满量程点 */
    s_press.p1_kpa = known_kpa;
    s_press.v1_mv = (float)s_press.mv;
}
