# 气球充放气测控与多传感器采集系统

> 基于 STM32F103C8T6 的气球充放气测控与多传感器采集系统：用 PWM 控制气泵，实时采集压力/温度/供电电压，通过 OLED 本地显示、串口上传上位机，并实现分级超压保护。

## 项目背景
本课题需要稳定控制气泵对气球进行充放气，并实时记录气路压力变化。系统由 STM32 固件、MOSFET 气泵驱动、HDP500 压力传感器、OLED 显示和 Python 上位机组成。

## 系统架构
系统采用分层设计：应用层（状态机、保护逻辑、协议、UI）、设备层（PWM、ADC 滤波与标定）、平台层（时钟、GPIO、时间片调度）。基于 TIM4 的 1ms 时基，统一调度 6 个周期任务，保证系统实时性与稳定性。

## 功能
- **气泵控制**：TIM2_CH1 输出 1kHz PWM，支持 0~100% 占空比、2s 缓启动及最小可启动占空比约束。
- **多传感器采集**：压力(ADC)+MCU 内部温度+Vref 供电电压，统一为 `SensorFrame_t` 数据结构。
- **标定与滤波**：ADC 过采样 16 次 + 8 点滑动平均 + 零点/量程点双点标定。
- **安全保护**：启动屏蔽 3s + 连续 3 次软阈值确认 + 硬阈值立即停机 + 急停中断锁存。
- **人机交互**：OLED 菜单与四按键扫描，本地查看数据与执行标定。
- **串口通信**：自定义二进制帧协议（AA 55 LEN TYPE PAYLOAD XOR），实时上传数据与接收控制命令。
- **上位机**：Python 解析帧数据，输出 CSV 并绘制气压-时间曲线。

## 硬件清单
| 部件 | 型号/规格 | 作用 |
|---|---|---|
| MCU | STM32F103C8T6 | 采样、控制、串口 |
| 压力变送器 | HDP500 (24V, 0~5V, 0~20kPa) | 采集气路压力 |
| 气泵 | 微型气泵 (5V/12V) | 充气执行机构 |
| 驱动 | MOSFET 模块 (IRLZ44N) | 驱动气泵 |
| 显示屏 | OLED (I2C) | 本地显示 |
| 供电 | 24V 直流电源 | 单独给 HDP500 供电 |
| 其他 | 续流二极管, 分压电阻等 | 保护与信号调理 |

## 引脚分配
| STM32 引脚 | 功能 | 连接目标 |
|---|---|---|
| PA0 / TIM2_CH1 | 气泵 PWM | MOSFET 栅极(经 100Ω) |
| PA1 | 状态 LED | 板载 LED1(低电平点亮) |
| PA3 | 急停输入 | 独立按键(EXTI 中断) |
| PA4 / ADC1_IN4 | HDP500 信号输入 | 经 2:1 分压后的 0~2.5V |
| PA9 / PA10 | USART1 | USB-TTL 的 TXD / RXD |
| PA13 / PA14 | SWD | ST-Link 调试下载 |
| PB0, PB1, PB10, PB11 | 按键 | KEY_BACK, KEY_UP, KEY_ENTER, KEY_DOWN |
| PB8, PB9 | OLED | SCL, SDA (I2C) |
| PB12 | 蜂鸣器 | 报警提示 |
| PB13 | 气泵使能 | MOS 模块 EN(可选) |

## 串口协议
采用自定义二进制帧结构：`AA 55 LEN TYPE PAYLOAD... XOR`
- 物理层：USART1，115200，8N1
- 下行命令：控制启停、设置 PWM、标定、设置阈值等。
- 上行数据：`DATA` 帧（包含时间戳、压力、温度、电压、ADC原始值、PWM状态、故障位等 17 字节）。
- 详细说明见仓库中 `host/pump_logger_README.md`。

## 快速开始

### 1. 编译固件
1. 使用 Keil MDK5 打开根目录下的 `Project.uvprojx`。
2. 工程基于标准库模板，包含 `App`, `Hardware`, `Library`, `Start`, `System`, `User` 分组。
3. 确保已勾选 `C99 Mode` 和 `Use MicroLIB`。
4. 编译并下载到 STM32F103C8T6。

### 2. 运行上位机
```bash
cd host
pip install -r requirements_pump_logger.txt

# 采集并写 CSV 
python pump_logger.py COM5 experiment_001.csv

# 交互模式支持输入指令：
#   log on / log off
#   start 60 2000
#   stop
#   duty 70
#   th 4.0
#   q

# 绘制气压曲线
python plot_pressure.py experiment_001.csv

```
## 实验结果
系统成功实现了气球充放气过程的完整监测。曲线呈现典型的“初始峰值 → 回落 → 稳定膨胀 → 停止后骤降 → 缓慢恢复”阶段性特征。

![压力曲线](data/figures/pressure_curve.png)

## 技术亮点与我的工作
- **架构设计**：基于 TIM4 时间片调度器管理 6 个周期任务，解决裸机开发中任务阻塞问题。
- **硬件链路**：完成 HDP500 传感器的 2:1 分压与共地设计，结合 16 次过采样与双点标定，大幅提高精度。
- **安全逻辑**：设计多级超压保护（启动屏蔽+连续确认+硬阈值），配合 EXTI 急停中断锁存，防止误触发与爆气危险。
- **全栈开发**：从底层外设驱动、应用层状态机，到自定义帧协议与 Python 上位机全链路独立完成。

## 目录结构
```text
├─ App/            应用层 (control, pump, sensor, protocol, ui等)
├─ Hardware/       外设驱动 (OLED, LED, Key)
├─ Library/        STM32 标准外设库
├─ Start/          CMSIS 与启动文件
├─ System/         延时等系统函数
├─ User/           main.c、中断、配置
├─ host/           Python 上位机 (pump_logger, plot_pressure)
├─ data/           样例 CSV 与压力曲线
└─ media/          演示 GIF 和视频预留
