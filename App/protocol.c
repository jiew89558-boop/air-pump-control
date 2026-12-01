#include "protocol.h"
#include "app_config.h"
#include "board.h"
#include "control.h"
#include "pressure.h"
#include "sensor.h"
#include "pump.h"

/* ============================================================
 * 接收环形缓冲: 中断只写, 任务只读
 * ============================================================ */
static volatile uint8_t  s_rx_buf[PROTO_RX_BUFFER_SIZE];
static volatile uint16_t s_rx_head = 0;
static volatile uint16_t s_rx_tail = 0;
static volatile uint16_t s_rx_overflow = 0;

static uint8_t  s_tx_buf[PROTO_TX_BUFFER_SIZE];
static uint8_t  s_logging = 0;
static uint32_t s_last_log_tick = 0;

void Protocol_RxByteFromISR(uint8_t byte)
{
    uint16_t next = (uint16_t)((s_rx_head + 1u) % PROTO_RX_BUFFER_SIZE);

    if (next == s_rx_tail) {
        s_rx_overflow++;
        return;   /* 缓冲满, 丢弃新字节 */
    }

    s_rx_buf[s_rx_head] = byte;
    s_rx_head = next;
}

static uint8_t protocol_rx_pop(uint8_t *byte)
{
    if (s_rx_head == s_rx_tail) {
        return 0;
    }
    *byte = s_rx_buf[s_rx_tail];
    s_rx_tail = (uint16_t)((s_rx_tail + 1u) % PROTO_RX_BUFFER_SIZE);
    return 1;
}

/* ============================================================
 * 发送
 * 只在任务上下文调用, 帧很短, 阻塞发送可控
 * ============================================================ */
static void protocol_uart_send(const uint8_t *data, uint16_t len)
{
    for (uint16_t i = 0; i < len; i++) {
        while (USART_GetFlagStatus(PROTO_UART, USART_FLAG_TXE) == RESET);
        USART_SendData(PROTO_UART, data[i]);
    }
    while (USART_GetFlagStatus(PROTO_UART, USART_FLAG_TC) == RESET);
}

static void protocol_send_frame(uint8_t type, const uint8_t *payload, uint8_t payload_len)
{
    uint8_t len = (uint8_t)(payload_len + 2u);   /* type + payload + checksum */
    uint8_t idx = 0;
    uint8_t checksum = type;

    if (len > PROTO_MAX_PAYLOAD) {
        return;
    }

    s_tx_buf[idx++] = PROTO_HEADER1;
    s_tx_buf[idx++] = PROTO_HEADER2;
    s_tx_buf[idx++] = len;
    s_tx_buf[idx++] = type;

    for (uint8_t i = 0; i < payload_len; i++) {
        s_tx_buf[idx++] = payload[i];
        checksum ^= payload[i];
    }
    s_tx_buf[idx++] = checksum;

    protocol_uart_send(s_tx_buf, idx);
}

static void protocol_send_ack(uint8_t cmd, uint8_t result)
{
    uint8_t payload[2] = { cmd, result };
    protocol_send_frame(RSP_ACK, payload, 2u);
}

void Protocol_SendData(const SensorFrame_t *frame)
{
    uint8_t p[17];
    int32_t pressure_x100;
    int16_t temp_x100;

    if (frame == 0) {
        return;
    }

    pressure_x100 = (int32_t)(frame->pressure_kpa * 100.0f);
    temp_x100     = (int16_t)(frame->temperature_c * 100.0f);

    p[0]  = (uint8_t)(frame->tick_ms >> 24);
    p[1]  = (uint8_t)(frame->tick_ms >> 16);
    p[2]  = (uint8_t)(frame->tick_ms >> 8);
    p[3]  = (uint8_t)(frame->tick_ms);

    p[4]  = (uint8_t)((uint32_t)pressure_x100 >> 24);
    p[5]  = (uint8_t)((uint32_t)pressure_x100 >> 16);
    p[6]  = (uint8_t)((uint32_t)pressure_x100 >> 8);
    p[7]  = (uint8_t)((uint32_t)pressure_x100);

    p[8]  = (uint8_t)((uint16_t)temp_x100 >> 8);
    p[9]  = (uint8_t)((uint16_t)temp_x100);
	
	p[10] = (uint8_t)(((uint16_t)frame->supply_mv) >> 8);
	p[11] = (uint8_t)((uint16_t)frame->supply_mv);

    p[12] = (uint8_t)(frame->pressure_raw >> 8);
    p[13] = (uint8_t)(frame->pressure_raw);

    p[14] = frame->duty_percent;
    p[15] = frame->state;
    p[16] = frame->fault;

    protocol_send_frame(RSP_DATA, p, sizeof(p));
}

void Protocol_SendEvent(uint8_t code, uint16_t value)
{
    uint8_t p[3];
    p[0] = code;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value);
    protocol_send_frame(RSP_EVENT, p, 3u);
}

void Protocol_SendText(const char *text)
{
    uint8_t len = 0;

    while (text[len] != '\0' && len < PROTO_MAX_PAYLOAD) {
        len++;
    }
    protocol_send_frame(RSP_LOG, (const uint8_t *)text, len);
}

/* ============================================================
 * 命令处理
 * ============================================================ */
static void protocol_handle_command(uint8_t cmd, const uint8_t *payload, uint8_t len)
{
    switch (cmd) {
    case CMD_PING:
        protocol_send_ack(cmd, ACK_OK);
        break;

    case CMD_START:
        if (len >= 3u) {
            uint16_t ramp = (uint16_t)((payload[1] << 8) | payload[2]);
            if (Control_IsProtected()) {
                protocol_send_ack(cmd, ACK_PROTECTED);
            } else {
                Control_Start(payload[0], ramp);
                protocol_send_ack(cmd, ACK_OK);
            }
        } else {
            protocol_send_ack(cmd, ACK_PARAM_ERR);
        }
        break;

    case CMD_STOP:
        Control_Stop();
        protocol_send_ack(cmd, ACK_OK);
        break;

    case CMD_SET_DUTY:
        if (len >= 1u) {
            Control_SetDuty(payload[0]);
            protocol_send_ack(cmd, ACK_OK);
        } else {
            protocol_send_ack(cmd, ACK_PARAM_ERR);
        }
        break;

    case CMD_SET_THRESH:
        if (len >= 2u) {
            int16_t kpa_x100 = (int16_t)((payload[0] << 8) | payload[1]);
            Control_SetThreshold((float)kpa_x100 / 100.0f);
            protocol_send_ack(cmd, ACK_OK);
        } else {
            protocol_send_ack(cmd, ACK_PARAM_ERR);
        }
        break;

    case CMD_RESET_PROTECT:
        Control_ResetProtect();
        protocol_send_ack(cmd, Control_IsProtected() ? ACK_BUSY : ACK_OK);
        break;

    case CMD_CAL_ZERO:
        Pressure_CalibrateZero();
        protocol_send_ack(cmd, ACK_OK);
        break;

    case CMD_CAL_SPAN:
        if (len >= 2u) {
            int16_t kpa_x100 = (int16_t)((payload[0] << 8) | payload[1]);
            Pressure_CalibrateSpan((float)kpa_x100 / 100.0f);
            protocol_send_ack(cmd, ACK_OK);
        } else {
            protocol_send_ack(cmd, ACK_PARAM_ERR);
        }
        break;

    case CMD_GET_DATA:
        Protocol_SendData(Sensor_GetFrame());
        break;

    case CMD_START_LOG:
        s_logging = 1;
        s_last_log_tick = Board_GetTick();
        protocol_send_ack(cmd, ACK_OK);
        break;

    case CMD_STOP_LOG:
        s_logging = 0;
        protocol_send_ack(cmd, ACK_OK);
        break;

    case CMD_EMERGENCY:
        Control_EmergencyStop();
        protocol_send_ack(cmd, ACK_OK);
        break;

    default:
        protocol_send_ack(cmd, ACK_INVALID_CMD);
        break;
    }
}

/* ============================================================
 * 帧解析状态机, 在任务上下文运行
 * ============================================================ */
typedef enum {
    PS_HEAD1 = 0,
    PS_HEAD2,
    PS_LEN,
    PS_TYPE,
    PS_PAYLOAD,
    PS_CHECK
} ParseState_t;

static ParseState_t s_parse = PS_HEAD1;
static uint8_t s_len;
static uint8_t s_type;
static uint8_t s_payload[PROTO_MAX_PAYLOAD];
static uint8_t s_payload_idx;
static uint8_t s_checksum;

static void protocol_parse_byte(uint8_t byte)
{
    switch (s_parse) {
    case PS_HEAD1:
        if (byte == PROTO_HEADER1) s_parse = PS_HEAD2;
        break;

    case PS_HEAD2:
        s_parse = (byte == PROTO_HEADER2) ? PS_LEN : PS_HEAD1;
        break;

    case PS_LEN:
        if ((byte >= 2u) && (byte <= PROTO_MAX_PAYLOAD)) {
            s_len = byte;
            s_payload_idx = 0;
            s_parse = PS_TYPE;
        } else {
            s_parse = PS_HEAD1;
        }
        break;

    case PS_TYPE:
        s_type = byte;
        s_checksum = byte;
        s_parse = (s_len > 2u) ? PS_PAYLOAD : PS_CHECK;
        break;

    case PS_PAYLOAD:
        s_payload[s_payload_idx++] = byte;
        s_checksum ^= byte;
        if (s_payload_idx >= (uint8_t)(s_len - 2u)) {
            s_parse = PS_CHECK;
        }
        break;

    case PS_CHECK:
        if (byte == s_checksum) {
            protocol_handle_command(s_type, s_payload, (uint8_t)(s_len - 2u));
        }
        s_parse = PS_HEAD1;
        break;

    default:
        s_parse = PS_HEAD1;
        break;
    }
}

void Protocol_Init(void)
{
    GPIO_InitTypeDef gpio;
    USART_InitTypeDef uart;
    NVIC_InitTypeDef nvic;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_USART1, ENABLE);

    gpio.GPIO_Pin   = GPIO_Pin_9;
    gpio.GPIO_Mode  = GPIO_Mode_AF_PP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &gpio);

    gpio.GPIO_Pin  = GPIO_Pin_10;
    gpio.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(GPIOA, &gpio);

    uart.USART_BaudRate            = PROTO_UART_BAUDRATE;
    uart.USART_WordLength          = USART_WordLength_8b;
    uart.USART_StopBits            = USART_StopBits_1;
    uart.USART_Parity              = USART_Parity_No;
    uart.USART_Mode                = USART_Mode_Rx | USART_Mode_Tx;
    uart.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_Init(PROTO_UART, &uart);

    USART_ITConfig(PROTO_UART, USART_IT_RXNE, ENABLE);
    USART_Cmd(PROTO_UART, ENABLE);

    nvic.NVIC_IRQChannel                   = USART1_IRQn;
    nvic.NVIC_IRQChannelPreemptionPriority = 2;
    nvic.NVIC_IRQChannelSubPriority        = 1;
    nvic.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Init(&nvic);

    s_rx_head = 0;
    s_rx_tail = 0;
    s_rx_overflow = 0;
    s_logging = 0;
    s_parse = PS_HEAD1;
}

void USART1_IRQHandler(void)
{
    if (USART_GetITStatus(PROTO_UART, USART_IT_RXNE) != RESET) {
        uint8_t byte = (uint8_t)(USART_ReceiveData(PROTO_UART) & 0xFFu);
        Protocol_RxByteFromISR(byte);
    }
}

void Protocol_Task(void)
{
    uint8_t byte;

    while (protocol_rx_pop(&byte)) {
        protocol_parse_byte(byte);
    }

    if (s_logging) {
        uint32_t now = Board_GetTick();
        if ((now - s_last_log_tick) >= PROTO_LOG_PERIOD_MS) {
            s_last_log_tick = now;
            Protocol_SendData(Sensor_GetFrame());
        }
    }
}

uint8_t Protocol_IsLogging(void)
{
    return s_logging;
}

void Protocol_SetLogging(uint8_t on)
{
    s_logging = on ? 1u : 0u;
    s_last_log_tick = Board_GetTick();
}

uint16_t Protocol_GetRxOverflow(void)
{
    return s_rx_overflow;
}
