# pump_logger.py 使用说明

这是给 `balloon-pump-stm32` 项目用的专用数据记录程序。它不会每 100 ms 刷屏，默认每秒只打印一行状态；数据会写入 CSV，并在退出时可选生成 Excel 文件。

## 1. 安装依赖

```bash
pip install pyserial pandas openpyxl
```

`pyserial` 用于串口，`pandas` 和 `openpyxl` 用于生成 Excel。只有 CSV 也能用，但安装后更方便。

## 2. 查看串口

```bash
python pump_logger.py --list
```

## 3. 开始记录

```bash
python pump_logger.py COM3 --name balloon_001
```

把 `COM3` 换成你自己的串口。程序会在脚本目录下创建 `data/` 文件夹，并生成：

```text
data/balloon_001_20261012_153000.csv
data/balloon_001_20261012_153000.xlsx
```

如果不想生成 Excel：

```bash
python pump_logger.py COM3 --name balloon_001 --no-excel
```

如果想连接后自动开始记录：

```bash
python pump_logger.py COM3 --name balloon_001 --auto-log
```

## 4. 可用命令

程序运行后，在同一个终端窗口输入：

```text
help                    查看命令
log on                  开始周期采集
log off                 停止周期采集
start 60 2000           启动气泵, 60% 占空比, 2 秒缓启动
stop                    停止气泵
duty 60                 设置占空比
th 4.0                  设置软保护阈值 4.0 kPa
zero                    零点标定, 传感器必须接大气
span 10.0               量程标定, 当前已知压力 10.0 kPa
get                     请求一帧数据
ping                    测试通信
reset                   复位保护
estop                   紧急停机
mark 开始充气            给当前时刻加实验标记
status                  显示当前记录状态
q                       退出并保存文件
```

## 5. 数据列

CSV 和 Excel 的 `data` 工作表包含：

```text
tick_ms
host_time
pressure_kpa
pressure_valid
temperature_c
supply_mv
pressure_raw
duty_percent
state_code
state_name
fault_code
fault_names
mark
```

Excel 还会生成：

- `data`：原始数据；
- `summary`：样本数、压力最大/最小/平均、温度、供电、故障帧数；
- `events`：你用 `mark` 添加的实验事件。

## 6. 典型实验流程

```text
python pump_logger.py COM3 --name balloon_001

zero
span 10.0
log on
mark 初始状态
start 60 2000
mark 开始充气
stop
mark 停止充气
log off
q
```

CSV 可以直接用 Excel 打开；如果生成了 xlsx，直接看 `data` 表即可。
