#include "ui.h"
#include "app_config.h"
#include "app_types.h"
#include "board.h"
#include "control.h"
#include "pressure.h"
#include "pump.h"
#include "sensor.h"
#include "protocol.h"
#include "OLED.h"

typedef enum {
    UI_PAGE_MAIN = 0,
    UI_PAGE_CONTROL,
    UI_PAGE_DETECT,
    UI_PAGE_CALIB
} UiPage_t;

static UiPage_t s_page = UI_PAGE_MAIN;
static uint8_t  s_main_cursor = 0;
static uint8_t  s_calib_cursor = 0;
static uint8_t  s_refresh_div = 0;

/* 显示带符号小数: 符号 + int_len 位整数 + 小数点 + 2 位小数 */
static void ui_show_float(uint8_t line, uint8_t col, float value, uint8_t int_len)
{
    int32_t scaled = (int32_t)(value * 100.0f);
    int32_t ip = scaled / 100;
    int32_t fp = scaled % 100;

    if (fp < 0) {
        fp = -fp;
    }

    OLED_ShowSignedNum(line, col, ip, int_len);
    OLED_ShowString(line, (uint8_t)(col + int_len + 1u), ".");
    OLED_ShowNum(line, (uint8_t)(col + int_len + 2u), (uint32_t)fp, 2);
}

static void ui_render_main(void)
{
    OLED_ShowString(1, 1, "Balloon Pump");
    OLED_ShowString(2, 1, s_main_cursor == 0 ? "> Air Ctrl" : "  Air Ctrl");
    OLED_ShowString(3, 1, s_main_cursor == 1 ? "> Detect"   : "  Detect");
    OLED_ShowString(4, 1, s_main_cursor == 2 ? "> Calib"    : "  Calib");
}

static void ui_render_control(void)
{
    const SensorFrame_t *f = Sensor_GetFrame();

    OLED_ShowString(1, 1, "PWM Control");
    OLED_ShowString(2, 1, "Duty:");
    OLED_ShowNum(2, 7, Pump_GetTargetDuty(), 3);
    OLED_ShowString(2, 10, "%");
    OLED_ShowString(3, 1, Pump_IsRunning() ? "Run: YES" : "Run: NO ");
    OLED_ShowString(4, 1, "ENTER Start/Stop");
    (void)f;
}

static void ui_render_detect(void)
{
    OLED_ShowString(1, 1, "Pressure Detect");
    OLED_ShowString(2, 1, "Now:");
    ui_show_float(2, 6, Pressure_IsValid() ? Pressure_GetKPa() : 0.0f, 2);
    OLED_ShowString(2, 13, "kPa");
    OLED_ShowString(3, 1, "Max:");
    ui_show_float(3, 6, Sensor_GetMaxKPa(), 2);
    OLED_ShowString(3, 13, "kPa");
    OLED_ShowString(4, 1, "TH :");
    ui_show_float(4, 6, Control_GetThreshold(), 2);
    OLED_ShowString(4, 13, "kPa");
}

static void ui_render_calib(void)
{
    OLED_ShowString(1, 1, "Calibration");
    OLED_ShowString(2, 1, s_calib_cursor == 0 ? "> Zero" : "  Zero");
    OLED_ShowString(3, 1, s_calib_cursor == 1 ? "> Span" : "  Span");
    OLED_ShowString(4, 1, "Hold 0 kPa first");
}

static void ui_render(void)
{
    if (Control_IsProtected()) {
        OLED_ShowString(1, 1, "!! ALARM !!");
        OLED_ShowString(2, 1, "Pressure:");
        ui_show_float(2, 10, Pressure_IsValid() ? Pressure_GetKPa() : 0.0f, 2);
        OLED_ShowString(3, 1, (char *)Control_GetStateString());
        OLED_ShowString(4, 1, "ENTER Reset");
        return;
    }

    switch (s_page) {
    case UI_PAGE_MAIN:    ui_render_main();    break;
    case UI_PAGE_CONTROL: ui_render_control(); break;
    case UI_PAGE_DETECT:  ui_render_detect();  break;
    case UI_PAGE_CALIB:   ui_render_calib();   break;
    default:              ui_render_main();    break;
    }
}

static void ui_handle_key(KeyEvent_t key)
{
    if (key == KEY_EVENT_NONE) {
        return;
    }

    if (key == KEY_EVENT_BACK_LONG) {
        Control_EmergencyStop();
        return;
    }

    if (Control_IsProtected()) {
        if (key == KEY_EVENT_ENTER) {
            Control_ResetProtect();
            OLED_Clear();
        }
        return;
    }

    switch (s_page) {
    case UI_PAGE_MAIN:
        if (key == KEY_EVENT_UP) {
            if (s_main_cursor > 0u) s_main_cursor--;
        } else if (key == KEY_EVENT_DOWN) {
            if (s_main_cursor < 2u) s_main_cursor++;
        } else if (key == KEY_EVENT_ENTER) {
            s_page = (s_main_cursor == 0u) ? UI_PAGE_CONTROL :
                     (s_main_cursor == 1u) ? UI_PAGE_DETECT  : UI_PAGE_CALIB;
            OLED_Clear();
        }
        break;

    case UI_PAGE_CONTROL:
        if (key == KEY_EVENT_UP) {
            uint8_t d = Pump_GetTargetDuty();
            Control_SetDuty((uint8_t)((d + 5u > 100u) ? 100u : (d + 5u)));
        } else if (key == KEY_EVENT_DOWN) {
            uint8_t d = Pump_GetTargetDuty();
            Control_SetDuty((d >= 5u) ? (uint8_t)(d - 5u) : 0u);
        } else if (key == KEY_EVENT_ENTER) {
            if (Pump_IsRunning()) {
                Control_Stop();
            } else {
                Control_Start(Pump_GetTargetDuty(), PUMP_DEFAULT_RAMP_MS);
            }
        } else if (key == KEY_EVENT_BACK) {
            s_page = UI_PAGE_MAIN;
            OLED_Clear();
        }
        break;

    case UI_PAGE_DETECT:
        if (key == KEY_EVENT_BACK) {
            s_page = UI_PAGE_MAIN;
            OLED_Clear();
        }
        break;

    case UI_PAGE_CALIB:
        if (key == KEY_EVENT_UP) {
            if (s_calib_cursor > 0u) s_calib_cursor--;
        } else if (key == KEY_EVENT_DOWN) {
            if (s_calib_cursor < 1u) s_calib_cursor++;
        } else if (key == KEY_EVENT_ENTER) {
            if (s_calib_cursor == 0u) {
                Pressure_CalibrateZero();
            } else {
                /* 第二点默认按 5kPa 标定, 也可通过串口 CAL_SPAN 指定 */
                Pressure_CalibrateSpan(5.0f);
            }
        } else if (key == KEY_EVENT_BACK) {
            s_page = UI_PAGE_MAIN;
            OLED_Clear();
        }
        break;

    default:
        s_page = UI_PAGE_MAIN;
        break;
    }
}

void UI_Init(void)
{
    OLED_Init();
    OLED_Clear();
    OLED_ShowString(1, 1, APP_VERSION_STRING);
    OLED_ShowString(2, 1, "Initializing...");
}

void UI_Task(void)
{
    ui_handle_key(Board_KeyScan());

    s_refresh_div++;
    if (s_refresh_div >= 4u) {   /* 每 200ms 刷新一次, 降低软件 I2C 负担 */
        s_refresh_div = 0;
        ui_render();
    }
}
