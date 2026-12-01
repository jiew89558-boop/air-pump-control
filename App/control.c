#include "control.h"
#include "app_config.h"
#include "board.h"
#include "pump.h"
#include "sensor.h"
#include "pressure.h"

typedef struct {
    SysState_t state;
    uint8_t    fault;
    uint8_t    protected;
    uint8_t    over_count;
    uint8_t    stuck_count;
    uint32_t   inflate_start_tick;
    uint32_t   low_pressure_start_tick;
    float      threshold_kpa;
} ControlState_t;

static ControlState_t s_ctrl;

static void control_trip(uint8_t fault)
{
    Pump_EmergencyStop();
    s_ctrl.state     = SYS_STATE_ALARM;
    s_ctrl.fault    |= fault;
    s_ctrl.protected = 1;
    Sensor_SetState(SYS_STATE_ALARM);
    Sensor_SetFault(s_ctrl.fault);
    Board_BuzzerPattern(3);
    Board_LedSet(1);
}

void Control_Init(void)
{
    s_ctrl.state              = SYS_STATE_IDLE;
    s_ctrl.fault              = FAULT_NONE;
    s_ctrl.protected          = 0;
    s_ctrl.over_count         = 0;
    s_ctrl.stuck_count        = 0;
    s_ctrl.inflate_start_tick = 0;
    s_ctrl.low_pressure_start_tick = 0;
    s_ctrl.threshold_kpa      = PROTECT_SOFT_LIMIT_KPA;
    Pump_Stop();
    Sensor_SetState(SYS_STATE_IDLE);
    Sensor_SetFault(FAULT_NONE);
    Board_BuzzerPattern(0);
}

void Control_Start(uint8_t duty_percent, uint16_t ramp_ms)
{
    if (s_ctrl.protected || (s_ctrl.state == SYS_STATE_ALARM)) {
        return;
    }

    if (!Pressure_IsValid() ||
        (s_ctrl.fault & (FAULT_SENSOR_OPEN | FAULT_ADC_TIMEOUT))) {
        return;
    }

    s_ctrl.state              = SYS_STATE_INFLATING;
    s_ctrl.over_count         = 0;
    s_ctrl.stuck_count        = 0;
    s_ctrl.inflate_start_tick = Board_GetTick();
    s_ctrl.low_pressure_start_tick = s_ctrl.inflate_start_tick;

    Sensor_SetState(SYS_STATE_INFLATING);
    Sensor_ResetStats();
    Pump_Start(duty_percent, ramp_ms);
}

void Control_Stop(void)
{
    if (s_ctrl.state == SYS_STATE_INFLATING) {
        Pump_Stop();
        s_ctrl.state = SYS_STATE_HOLD;
        Sensor_SetState(SYS_STATE_HOLD);
    } else if (s_ctrl.state == SYS_STATE_IDLE) {
        Pump_Stop();
    }
}

void Control_SetDuty(uint8_t duty_percent)
{
    if (s_ctrl.protected) {
        return;
    }
    Pump_SetDuty(duty_percent);
}

void Control_EmergencyStop(void)
{
    control_trip(FAULT_ESTOP);
}

void Control_ResetProtect(void)
{
    /* 只有在压力回落到软阈值以下时才允许复位 */
    const SensorFrame_t *f = Sensor_GetFrame();

    if (f->pressure_kpa > s_ctrl.threshold_kpa) {
        return;
    }

    Board_ClearEstop();
    s_ctrl.fault      = FAULT_NONE;
    s_ctrl.protected  = 0;
    s_ctrl.over_count = 0;
    s_ctrl.stuck_count = 0;
    s_ctrl.low_pressure_start_tick = 0;
    s_ctrl.state      = SYS_STATE_IDLE;
    Pump_Stop();
    Sensor_SetState(SYS_STATE_IDLE);
    Sensor_SetFault(FAULT_NONE);
    Board_BuzzerPattern(0);
    Board_LedSet(0);
}

void Control_SetThreshold(float kpa)
{
    if ((kpa > 0.1f) && (kpa <= PROTECT_HARD_LIMIT_KPA)) {
        s_ctrl.threshold_kpa = kpa;
    }
}

float Control_GetThreshold(void)
{
    return s_ctrl.threshold_kpa;
}

void Control_Task(void)
{
    const SensorFrame_t *f = Sensor_GetFrame();
    uint32_t now = Board_GetTick();

    if (Board_IsEstopLatched() && !s_ctrl.protected) {
        control_trip(FAULT_ESTOP);
        return;
    }

    if (s_ctrl.state == SYS_STATE_ALARM) {
        Board_BuzzerPattern(3);
        return;
    }

    if (!Pressure_IsValid()) {
        s_ctrl.fault |= FAULT_SENSOR_OPEN;
        Sensor_SetFault(s_ctrl.fault);

        if (s_ctrl.state == SYS_STATE_INFLATING) {
            control_trip(FAULT_SENSOR_OPEN);
        }
        return;
    }

    s_ctrl.fault &= (uint8_t)~FAULT_SENSOR_OPEN;
    Sensor_SetFault(s_ctrl.fault);

    if (s_ctrl.state == SYS_STATE_INFLATING) {
        if ((now - s_ctrl.inflate_start_tick) < PROTECT_STARTUP_BLANK_MS) {
            /* 气球首次膨胀存在压力峰值，启动阶段采用更高的安全上限。 */
            if (f->pressure_kpa >= PROTECT_STARTUP_HARD_LIMIT_KPA) {
                control_trip(FAULT_OVERPRESSURE);
            }
            return;
        }

        /* 启动完成后恢复正常的 5 kPa 硬保护。 */
        if (f->pressure_kpa >= PROTECT_HARD_LIMIT_KPA) {
            control_trip(FAULT_OVERPRESSURE);
            return;
        }

        if (f->pressure_kpa < 0.1f) {
            if (s_ctrl.stuck_count == 0u) {
                s_ctrl.low_pressure_start_tick = now;
            }
            s_ctrl.stuck_count++;
            if ((now - s_ctrl.low_pressure_start_tick) >=
                PROTECT_STUCK_TIMEOUT_MS) {
                control_trip(FAULT_SENSOR_OPEN);
                return;
            }
        } else {
            s_ctrl.stuck_count = 0;
        }

        if (f->pressure_kpa >= s_ctrl.threshold_kpa) {
			s_ctrl.over_count++;

			if (s_ctrl.over_count >= PROTECT_CONFIRM_COUNT) {
				s_ctrl.over_count = 0;

				/* 到达4kPa只停止，不锁存ALARM */
				Control_Stop();
				return;
			}
		} else {
			s_ctrl.over_count = 0;
		}
    } else if (s_ctrl.state == SYS_STATE_HOLD) {
        if (f->pressure_kpa >= PROTECT_HARD_LIMIT_KPA) {
            control_trip(FAULT_OVERPRESSURE);
        }
    }
}

SysState_t Control_GetState(void)
{
    return s_ctrl.state;
}

uint8_t Control_IsProtected(void)
{
    return s_ctrl.protected;
}

uint8_t Control_GetFault(void)
{
    return s_ctrl.fault;
}

const char *Control_GetStateString(void)
{
    switch (s_ctrl.state) {
    case SYS_STATE_IDLE:        return "IDLE";
    case SYS_STATE_INFLATING:   return "INFLATE";
    case SYS_STATE_HOLD:        return "HOLD";
    case SYS_STATE_ALARM:       return "ALARM";
    case SYS_STATE_CALIBRATION: return "CAL";
    default:                    return "INIT";
    }
}
