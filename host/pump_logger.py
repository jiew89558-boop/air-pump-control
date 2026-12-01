#!/usr/bin/env python3
"""STM32 气球气泵实验数据记录器.

特点:
- 只按固定时间打印状态, 不会像原脚本那样每 100ms 刷屏
- 自动写入 CSV, 使用 utf-8-sig, Excel 直接打开不乱码
- 可选生成 Excel: raw data + summary + events 三个工作表
- 支持实验标记: 输入 mark 开始充气 等, 方便后期分段处理

用法:
    python pump_logger.py --list
    python pump_logger.py COM3 --name balloon_001
    python pump_logger.py COM3 --auto-log --excel
    python pump_logger.py --selftest

依赖:
    pip install pyserial pandas openpyxl
"""

from __future__ import annotations

import argparse
import csv
import queue
import struct
import sys
import threading
import time
from datetime import datetime
from pathlib import Path


HEADER = (0xAA, 0x55)

CMD = {
    "ping": 0x01,
    "start": 0x10,
    "stop": 0x11,
    "duty": 0x12,
    "th": 0x13,
    "reset": 0x14,
    "zero": 0x15,
    "span": 0x16,
    "get": 0x20,
    "log on": 0x21,
    "log off": 0x22,
    "estop": 0xFF,
}

STATE_NAME = {
    0: "INIT",
    1: "IDLE",
    2: "INFLATING",
    3: "HOLD",
    4: "ALARM",
    5: "CALIBRATION",
}

FAULT_NAME = {
    0x01: "OVERPRESSURE",
    0x02: "ESTOP",
    0x04: "SENSOR",
    0x08: "ADC_TIMEOUT",
    0x10: "PROTOCOL",
}


def xor_checksum(data: bytes) -> int:
    value = 0
    for byte in data:
        value ^= byte
    return value


def build_frame(cmd: int, payload: bytes = b"") -> bytes:
    body = bytes([cmd]) + payload
    length = len(body) + 1
    return bytes([HEADER[0], HEADER[1], length]) + body + bytes([xor_checksum(body)])


def parse_command(text: str):
    parts = text.strip().lower().split()
    if not parts:
        return None
    if parts[0] == "log" and len(parts) == 2 and parts[1] in ("on", "off"):
        return build_frame(CMD[f"log {parts[1]}"])
    if parts[0] == "start" and len(parts) == 3:
        duty = max(0, min(100, int(parts[1])))
        ramp = max(0, min(65535, int(parts[2])))
        return build_frame(CMD["start"], bytes([duty, (ramp >> 8) & 0xFF, ramp & 0xFF]))
    if parts[0] == "duty" and len(parts) == 2:
        duty = max(0, min(100, int(parts[1])))
        return build_frame(CMD["duty"], bytes([duty]))
    if parts[0] == "th" and len(parts) == 2:
        value = int(float(parts[1]) * 100)
        return build_frame(CMD["th"], struct.pack(">h", value))
    if parts[0] == "span" and len(parts) == 2:
        value = int(float(parts[1]) * 100)
        return build_frame(CMD["span"], struct.pack(">h", value))
    if parts[0] in ("stop", "reset", "zero", "get", "ping", "estop"):
        return build_frame(CMD[parts[0]])
    return None


class FrameParser:
    def __init__(self, on_frame):
        self.on_frame = on_frame
        self.reset()

    def reset(self):
        self.state = 0
        self.length = 0
        self.body = bytearray()

    def feed(self, data: bytes):
        for byte in data:
            if self.state == 0:
                if byte == HEADER[0]:
                    self.state = 1
            elif self.state == 1:
                self.state = 2 if byte == HEADER[1] else 0
            elif self.state == 2:
                if 2 <= byte <= 66:
                    self.length = byte
                    self.body = bytearray()
                    self.state = 3
                else:
                    self.reset()
            elif self.state == 3:
                self.body.append(byte)
                if len(self.body) >= self.length - 1:
                    self.state = 4
            elif self.state == 4:
                if byte == xor_checksum(bytes(self.body)):
                    self.on_frame(bytes(self.body))
                self.reset()


class DataLogger:
    def __init__(self, csv_path: Path, xlsx_path: Path | None, experiment: str):
        self.csv_path = csv_path
        self.xlsx_path = xlsx_path
        self.experiment = experiment
        self.start_host_time = datetime.now().isoformat(timespec="seconds")
        self.end_host_time = None
        self.rows = 0
        self.first_tick_ms = None
        self.last_tick_ms = None
        self.last_pressure = None
        self.last_state = None
        self.last_fault = None
        self.events = []
        self.csv_file = open(csv_path, "w", newline="", encoding="utf-8-sig")
        self.writer = csv.writer(self.csv_file)
        self.writer.writerow(
            [
                "tick_ms",
                "host_time",
                "pressure_kpa",
                "pressure_valid",
                "temperature_c",
                "supply_mv",
                "pressure_raw",
                "duty_percent",
                "state_code",
                "state_name",
                "fault_code",
                "fault_names",
                "mark",
            ]
        )
        self.csv_file.flush()

    def write_data(self, row):
        tick_ms = row[0]
        self.rows += 1
        if self.first_tick_ms is None:
            self.first_tick_ms = tick_ms
        self.last_tick_ms = tick_ms
        self.last_pressure = row[2]
        self.last_state = row[9]
        self.last_fault = row[11]
        self.writer.writerow(row)
        if self.rows % 20 == 0:
            self.csv_file.flush()

    def mark(self, text: str):
        now = datetime.now().isoformat(timespec="seconds")
        self.events.append(
            {
                "tick_ms": self.last_tick_ms if self.last_tick_ms is not None else "",
                "host_time": now,
                "mark": text,
            }
        )

    def close(self):
        self.end_host_time = datetime.now().isoformat(timespec="seconds")
        self.csv_file.flush()
        self.csv_file.close()
        if self.xlsx_path is not None:
            self.export_excel()

    def export_excel(self):
        try:
            import pandas as pd
        except ImportError:
            print("[WARN] 未安装 pandas, 只保留了 CSV。安装: pip install pandas openpyxl")
            return

        try:
            df = pd.read_csv(self.csv_path)
            valid = df[df["pressure_valid"] == 1].copy()
            summary_rows = [
                ("experiment", self.experiment),
                ("start_host_time", self.start_host_time),
                ("end_host_time", self.end_host_time or ""),
                ("csv_file", str(self.csv_path)),
                ("samples", len(df)),
                ("duration_s", (float(df["tick_ms"].iloc[-1]) - float(df["tick_ms"].iloc[0])) / 1000.0 if len(df) else 0.0),
                ("pressure_valid_samples", len(valid)),
                ("pressure_min_kpa", float(valid["pressure_kpa"].min()) if len(valid) else ""),
                ("pressure_max_kpa", float(valid["pressure_kpa"].max()) if len(valid) else ""),
                ("pressure_mean_kpa", float(valid["pressure_kpa"].mean()) if len(valid) else ""),
                ("temperature_max_c", float(df["temperature_c"].max()) if len(df) else ""),
                ("supply_min_mv", int(df["supply_mv"].min()) if len(df) else ""),
                ("supply_max_mv", int(df["supply_mv"].max()) if len(df) else ""),
                ("fault_frames", int((df["fault_code"] != 0).sum()) if len(df) else 0),
            ]
            summary = pd.DataFrame(summary_rows, columns=["item", "value"])
            events = pd.DataFrame(self.events or [{"tick_ms": "", "host_time": "", "mark": ""}])

            with pd.ExcelWriter(self.xlsx_path, engine="openpyxl") as writer:
                df.to_excel(writer, sheet_name="data", index=False)
                summary.to_excel(writer, sheet_name="summary", index=False)
                events.to_excel(writer, sheet_name="events", index=False)

            try:
                from openpyxl import load_workbook

                wb = load_workbook(self.xlsx_path)
                for ws in wb.worksheets:
                    ws.freeze_panes = "A2"
                    ws.auto_filter.ref = ws.dimensions
                    for column_cells in ws.columns:
                        max_len = max(len(str(c.value)) if c.value is not None else 0 for c in column_cells)
                        ws.column_dimensions[column_cells[0].column_letter].width = min(max(max_len + 2, 10), 30)
                wb.save(self.xlsx_path)
            except Exception as exc:
                print(f"[WARN] Excel 格式美化失败: {exc}")

            print(f"[INFO] Excel 已生成: {self.xlsx_path}")
        except Exception as exc:
            print(f"[WARN] Excel 生成失败: {exc}")
            print("[WARN] CSV 文件仍然可用, Excel 可直接打开。")


def list_serial_ports():
    try:
        from serial.tools import list_ports
    except ImportError:
        print("[ERROR] 未安装 pyserial。安装: pip install pyserial")
        return
    ports = list(list_ports.comports())
    if not ports:
        print("[INFO] 没有发现串口设备")
        return
    for port in ports:
        print(f"{port.device}\t{port.description}")


def open_serial(port: str, baud: int):
    try:
        import serial
    except ImportError:
        raise SystemExit("[ERROR] 未安装 pyserial。安装: pip install pyserial")
    ser = serial.Serial(port, baud, timeout=0.05)
    time.sleep(0.2)
    return ser


def stdin_worker(cmd_queue: queue.Queue, stop_event: threading.Event):
    while not stop_event.is_set():
        try:
            line = sys.stdin.readline()
        except Exception:
            return
        if not line:
            return
        cmd_queue.put(line)


def run_serial(args):
    csv_path = Path(args.out_dir) / f"{args.name}_{datetime.now().strftime('%Y%m%d_%H%M%S')}.csv"
    xlsx_path = None if args.no_excel else csv_path.with_suffix(".xlsx")
    csv_path.parent.mkdir(parents=True, exist_ok=True)

    logger = DataLogger(csv_path, xlsx_path, args.name)
    print(f"[INFO] 数据文件: {csv_path}")
    if xlsx_path is not None:
        print(f"[INFO] Excel 文件: {xlsx_path} (退出时生成)")
    print("[INFO] 输入 help 查看命令; 输入 q 退出")

    ser = open_serial(args.port, args.baud)
    print(f"[INFO] 已连接 {args.port} @ {args.baud}")
    if args.auto_log:
        ser.write(build_frame(CMD["log on"]))
        print("[INFO] 已发送 log on")

    cmd_queue = queue.Queue()
    stop_event = threading.Event()
    threading.Thread(target=stdin_worker, args=(cmd_queue, stop_event), daemon=True).start()

    last_status_time = 0.0
    last_tick = None
    logging_on = args.auto_log

    def on_frame(body: bytes):
        nonlocal last_status_time, last_tick, logging_on
        frame_type = body[0]
        payload = body[1:]
        if frame_type == 0x90 and len(payload) >= 17:
            tick, pressure_x100, temp_x100, supply_mv, raw, duty, state, fault = struct.unpack(
                ">IihHHBBB", payload[:17]
            )
            pressure = pressure_x100 / 100.0
            temperature = temp_x100 / 100.0
            state_name = STATE_NAME.get(state, str(state))
            fault_names = "|".join(name for bit, name in FAULT_NAME.items() if fault & bit) or "-"

            tick_ok = last_tick is None or 0 <= tick - last_tick <= 200
            raw_ok = 0 <= raw <= 3400
            pressure_ok = -0.5 <= pressure <= 21.0
            duty_ok = 0 <= duty <= 100
            state_ok = 0 <= state <= 5

            pressure_valid = int(
                tick_ok
                and raw_ok
                and pressure_ok
                and duty_ok
                and state_ok
                and not (fault & 0x04)
            )

            if tick_ok:
                last_tick = tick

            host_time = datetime.now().isoformat(timespec="milliseconds")
            logger.write_data(
                [
                    tick,
                    host_time,
                    pressure,
                    pressure_valid,
                    temperature,
                    supply_mv,
                    raw,
                    duty,
                    state,
                    state_name,
                    fault,
                    fault_names,
                    "",
                ]
            )

            now = time.time()
            if now - last_status_time >= args.status_interval:
                last_status_time = now
                print(
                    f"[STATUS] t={tick/1000:8.3f}s samples={logger.rows:6d} "
                    f"P={pressure:7.2f}kPa T={temperature:6.2f}C "
                    f"Vdd={supply_mv}mV duty={duty}% state={state_name} fault={fault_names}"
                )
        elif frame_type == 0x81 and len(payload) >= 2:
            cmd, result = payload[0], payload[1]
            if cmd == CMD["log on"] and result == 0:
                logging_on = True
            elif cmd == CMD["log off"] and result == 0:
                logging_on = False
            print(f"[ACK] cmd=0x{cmd:02X} result={result}")
        elif frame_type == 0xA0 and len(payload) >= 3:
            value = (payload[1] << 8) | payload[2]
            print(f"[EVENT] code=0x{payload[0]:02X} value={value}")
        elif frame_type == 0xB0:
            text = payload.decode("ascii", errors="replace")
            if text.strip() != "MONITOR" or args.show_monitor:
                print(f"[LOG] {text}")

    parser = FrameParser(on_frame)
    try:
        while not stop_event.is_set():
            data = ser.read(256)
            if data:
                parser.feed(data)

            while not cmd_queue.empty():
                line = cmd_queue.get()
                text = line.strip()
                lower = text.lower()
                if lower in ("q", "quit", "exit"):
                    stop_event.set()
                    break
                if lower == "help":
                    print(
                        "[HELP] log on | log off | start 60 2000 | stop | duty 60 | "
                        "th 4.0 | reset | zero | span 10.0 | get | ping | estop | "
                        "mark 开始充气 | status | q"
                    )
                    continue
                if lower == "status":
                    print(
                        f"[STATUS] logging={logging_on} samples={logger.rows} "
                        f"last_pressure={logger.last_pressure} last_state={logger.last_state} "
                        f"csv={csv_path}"
                    )
                    continue
                if lower.startswith("mark "):
                    mark_text = text[5:].strip()
                    logger.mark(mark_text)
                    print(f"[MARK] {mark_text}")
                    continue
                frame = parse_command(text)
                if frame is not None:
                    ser.write(frame)
                    print(f"[TX] {frame.hex(' ').upper()}")
                elif text:
                    print("[WARN] 未知指令, 输入 help 查看可用命令")
    except KeyboardInterrupt:
        print("\n[INFO] 用户中断")
    finally:
        try:
            ser.close()
        except Exception:
            pass
        logger.close()
        print(f"[INFO] CSV 已保存: {csv_path}")
        if logger.xlsx_path is not None:
            print(f"[INFO] Excel: {logger.xlsx_path}")


def run_selftest():
    out_dir = Path(__file__).resolve().parent / "selftest_data"
    out_dir.mkdir(parents=True, exist_ok=True)
    csv_path = out_dir / "selftest.csv"
    xlsx_path = out_dir / "selftest.xlsx"
    logger = DataLogger(csv_path, xlsx_path, "selftest")

    def fake_payload(tick, pressure_x100, raw, duty, state, fault):
        return struct.pack(">IihHHBBB", tick, pressure_x100, 2600, 3300, raw, duty, state, fault)

    frames = [
        build_frame(0x90, fake_payload(0, 0, 0, 0, 1, 0)),
        build_frame(0x90, fake_payload(500, 100, 155, 60, 2, 0)),
        build_frame(0x90, fake_payload(1000, 200, 310, 60, 2, 0)),
        build_frame(0x90, fake_payload(1500, 300, 465, 60, 3, 0)),
    ]
    parser = FrameParser(lambda body: None)

    def on_frame(body: bytes):
        payload = body[1:]
        tick, pressure_x100, temp_x100, supply_mv, raw, duty, state, fault = struct.unpack(
            ">IihHHBBB", payload[:17]
        )
        logger.write_data(
            [
                tick,
                datetime.now().isoformat(timespec="milliseconds"),
                pressure_x100 / 100.0,
                1,
                temp_x100 / 100.0,
                supply_mv,
                raw,
                duty,
                state,
                STATE_NAME.get(state, str(state)),
                fault,
                "-",
                "",
            ]
        )

    parser.on_frame = on_frame
    for frame in frames:
        parser.feed(frame)
    logger.mark("selftest")
    logger.close()
    print(f"[SELFTEST] CSV: {csv_path}")
    print(f"[SELFTEST] Excel: {xlsx_path}")


def main():
    ap = argparse.ArgumentParser(description="STM32 气泵实验数据记录器")
    ap.add_argument("port", nargs="?", help="串口号, 例如 COM3")
    ap.add_argument("--list", action="store_true", help="列出可用串口")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--name", default="pump_data", help="实验名称, 用于文件名")
    ap.add_argument("--out-dir", default=str(Path(__file__).resolve().parent / "data"), help="输出目录")
    ap.add_argument("--auto-log", action="store_true", help="连接后自动发送 log on")
    ap.add_argument("--no-excel", action="store_true", help="只生成 CSV, 不生成 Excel")
    ap.add_argument("--status-interval", type=float, default=1.0, help="状态打印间隔, 秒")
    ap.add_argument("--show-monitor", action="store_true", help="显示 MONITOR 心跳文本")
    ap.add_argument("--selftest", action="store_true", help="不连接串口, 生成测试数据")
    args = ap.parse_args()

    if args.selftest:
        run_selftest()
        return
    if args.list:
        list_serial_ports()
        return
    if not args.port:
        ap.error("请指定串口, 例如 COM3; 或使用 --list 查看可用串口")
    run_serial(args)


if __name__ == "__main__":
    main()
