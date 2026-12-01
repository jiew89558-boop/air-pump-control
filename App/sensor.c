#include "sensor.h"
#include "app_config.h"
#include "pressure.h"
#include "pump.h"
#include "board.h"

static SensorFrame_t s_frame;
static float s_min_kpa = 1.0e9f;
static float s_max_kpa = -1.0e9f;

static float sensor_read_internal_temperature(void)
{
    uint16_t vref_raw = Pressure_AdcReadChannel(ADC_Channel_17);
    uint16_t temp_raw = Pressure_AdcReadChannel(ADC_Channel_16);
    float vdda_mv;
    float vsense_mv;

    if ((vref_raw == 0u) || (vref_raw == 0xFFFFu)) {
        return 0.0f;
    }

    vdda_mv = (INTERNAL_VREF_MV * PRESSURE_ADC_FULL_SCALE) / (float)vref_raw;
    vsense_mv = ((float)temp_raw * vdda_mv) / PRESSURE_ADC_FULL_SCALE;

    return ((INTERNAL_TEMP_V25_MV - vsense_mv) / INTERNAL_TEMP_SLOPE_MV) + 25.0f;
}

static float sensor_read_supply_mv(void)
{
    uint16_t vref_raw = Pressure_AdcReadChannel(ADC_Channel_17);

    if ((vref_raw == 0u) || (vref_raw == 0xFFFFu)) {
        return 0.0f;
    }
    return (INTERNAL_VREF_MV * PRESSURE_ADC_FULL_SCALE) / (float)vref_raw;
}

void Sensor_Init(void)
{
    s_frame.tick_ms      = 0;
    s_frame.pressure_kpa = PRESSURE_INVALID_KPA;
    s_frame.temperature_c = 0.0f;
    s_frame.supply_mv    = 0.0f;
    s_frame.pressure_raw = 0;
    s_frame.pressure_mv  = 0;
    s_frame.duty_percent = 0;
    s_frame.state        = SYS_STATE_INIT;
    s_frame.fault        = FAULT_NONE;
    s_min_kpa = 1.0e9f;
    s_max_kpa = -1.0e9f;
}

void Sensor_Task(void)
{
    s_frame.tick_ms       = Board_GetTick();
    s_frame.pressure_raw  = Pressure_GetRaw();
    s_frame.pressure_mv   = Pressure_GetMv();
    s_frame.duty_percent  = Pump_GetDuty();
    s_frame.temperature_c = sensor_read_internal_temperature();
    s_frame.supply_mv     = sensor_read_supply_mv();

    if (Pressure_IsValid()) {
        s_frame.pressure_kpa = Pressure_GetKPa();
        s_frame.fault &= (uint8_t)~FAULT_SENSOR_OPEN;

        if (s_frame.pressure_kpa < s_min_kpa) s_min_kpa = s_frame.pressure_kpa;
        if (s_frame.pressure_kpa > s_max_kpa) s_max_kpa = s_frame.pressure_kpa;
    } else {
        s_frame.pressure_kpa = PRESSURE_INVALID_KPA;
        s_frame.fault |= FAULT_SENSOR_OPEN;
    }
}

const SensorFrame_t *Sensor_GetFrame(void)
{
    return &s_frame;
}

void Sensor_SetState(uint8_t state)
{
    s_frame.state = state;
}

void Sensor_SetFault(uint8_t fault)
{
    s_frame.fault = fault;
}

float Sensor_GetMinKPa(void)
{
    return (s_min_kpa > 1.0e8f) ? 0.0f : s_min_kpa;
}

float Sensor_GetMaxKPa(void)
{
    return (s_max_kpa < -1.0e8f) ? 0.0f : s_max_kpa;
}

void Sensor_ResetStats(void)
{
    s_min_kpa = 1.0e9f;
    s_max_kpa = -1.0e9f;
}
