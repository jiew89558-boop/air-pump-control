#include "app.h"
#include "app_config.h"
#include "board.h"
#include "control.h"
#include "pressure.h"
#include "protocol.h"
#include "pump.h"
#include "scheduler.h"
#include "sensor.h"
#include "ui.h"

static uint32_t s_last_heartbeat = 0;
static uint32_t s_last_stats = 0;

static void app_task_monitor(void)
{
    uint32_t now = Board_GetTick();

    /* 心跳灯: 1Hz, 报警时快闪 */
    if (Control_IsProtected()) {
        Board_LedSet((now / 100u) & 1u);
    } else if ((now - s_last_heartbeat) >= 500u) {
        s_last_heartbeat = now;
        Board_LedToggle();
    }

    Board_BuzzerTask();

    /* 每 5 秒上报一次任务运行统计, 便于发现任务超时 */
    if ((now - s_last_stats) >= 5000u) {
        uint8_t count = 0;
        const SchedulerTask_t *table = Scheduler_GetTaskTable(&count);
        char text[48];

        s_last_stats = now;
        (void)table;
        (void)count;
        /* 这里只上报一个简单文本, 详细统计可以在 Keil 调试窗口查看 */
        Protocol_SendText("MONITOR");
        (void)text;
    }
}

void App_Init(void)
{
    Board_Init();
    Pump_Init();
    Pressure_Init();
    Sensor_Init();
    Control_Init();
    Protocol_Init();
    UI_Init();

    Scheduler_Init();
    Scheduler_Register("pressure",  Pressure_Task,      TASK_PERIOD_PRESSURE_MS);
	Scheduler_Register("pump",     Pump_Task,      TASK_PERIOD_PUMP_MS);
    Scheduler_Register("sensor",   Sensor_Task,    TASK_PERIOD_SENSOR_MS);
    Scheduler_Register("control",  Control_Task,   TASK_PERIOD_CONTROL_MS);
    Scheduler_Register("protocol", Protocol_Task,  TASK_PERIOD_PROTOCOL_MS);
    Scheduler_Register("ui",       UI_Task,        TASK_PERIOD_UI_MS);
    Scheduler_Register("monitor",  app_task_monitor, TASK_PERIOD_MONITOR_MS);
}
