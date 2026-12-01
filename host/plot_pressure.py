#!/usr/bin/env python3
"""绘制气球充放气气压-时间曲线.

用法:
    python plot_pressure.py experiment_001.csv
    python plot_pressure.py a.csv b.csv --show
"""

import argparse
import os

import matplotlib.pyplot as plt
import pandas as pd

STATE_NAME = {0: "INIT", 1: "IDLE", 2: "INFLATING", 3: "HOLD", 4: "ALARM", 5: "CALIBRATION"}


def plot_one(path, show=False, save=True):
    df = pd.read_csv(path)
    if df.empty:
        print(f"[WARN] {path} 没有数据")
        return

    duty_col = "duty_percent" if "duty_percent" in df.columns else "duty"
    state_col = "state_code" if "state_code" in df.columns else "state"

    required_columns = {
        "tick_ms",
        "pressure_kpa",
        "pressure_valid",
        duty_col,
        state_col,
    }
    missing_columns = required_columns - set(df.columns)
    if missing_columns:
        print(f"[ERROR] {path} 缺少列: {sorted(missing_columns)}")
        return

    df["tick_ms"] = pd.to_numeric(df["tick_ms"], errors="coerce")
    df["pressure_kpa"] = pd.to_numeric(df["pressure_kpa"], errors="coerce")
    df["pressure_valid"] = pd.to_numeric(
        df["pressure_valid"], errors="coerce"
    ).fillna(0)
    df[duty_col] = pd.to_numeric(df[duty_col], errors="coerce")
    df[state_col] = pd.to_numeric(df[state_col], errors="coerce")

    tick_delta = df["tick_ms"].diff()
    tick_ok = tick_delta.isna() | tick_delta.between(0, 200)

    valid = (
        df["tick_ms"].notna()
        & tick_ok
        & df["pressure_kpa"].between(-0.5, 21.0)
        & df["pressure_valid"].eq(1)
        & df[duty_col].between(0, 100)
        & df[state_col].isin([0, 1, 2, 3, 4, 5])
    )

    plot_df = df.loc[valid].copy()
    if plot_df.empty:
        print(f"[WARN] {path} 没有有效压力数据")
        return

    start_tick = plot_df["tick_ms"].iloc[0]
    t = (plot_df["tick_ms"] - start_tick) / 1000.0
    pressure = plot_df["pressure_kpa"]
    duty = plot_df[duty_col]
    state = plot_df[state_col]

    fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(12, 8), sharex=True)
    fig.suptitle(f"Balloon Inflation/Deflation: {os.path.basename(path)}")

    ax1.plot(
        t,
        pressure,
        color="tab:blue",
        linewidth=1.5,
        label="Pressure (kPa)",
    )

    peak_kpa = pressure.max()
    ax1.axhline(
        peak_kpa,
        color="tab:red",
        linestyle="--",
        alpha=0.5,
        label=f"Peak {peak_kpa:.2f} kPa",
    )

    for state_code, color in [
        (2, "tab:green"),
        (3, "tab:orange"),
        (4, "tab:red"),
    ]:
        mask = state == state_code
        if mask.any():
            ax1.fill_between(
                t,
                pressure.min(),
                pressure.max(),
                where=mask,
                color=color,
                alpha=0.08,
                label=STATE_NAME[state_code],
            )

    ax1.set_ylabel("Pressure (kPa)")
    ax1.grid(True, alpha=0.3)
    ax1.legend(loc="upper left", fontsize=8)

    ax2.plot(
        t,
        duty,
        color="tab:green",
        linewidth=1.2,
        label="PWM duty (%)",
    )
    ax2.set_xlabel("Time (s)")
    ax2.set_ylabel("Duty (%)")
    ax2.set_ylim(-5, 105)
    ax2.grid(True, alpha=0.3)
    ax2.legend(loc="upper left", fontsize=8)

    peak_idx = pressure.idxmax()
    peak_time = t.loc[peak_idx]
    peak_pressure = pressure.loc[peak_idx]

    ax1.annotate(
        f"Initial peak {peak_pressure:.2f} kPa",
        xy=(peak_time, peak_pressure),
        xytext=(peak_time + 0.5, peak_pressure),
        arrowprops=dict(arrowstyle="->", color="tab:red"),
        fontsize=8,
    )

    plt.tight_layout()

    if save:
        out = os.path.splitext(path)[0] + "_curve.png"
        fig.savefig(out, dpi=150)
        print(f"[INFO] 已保存 {out}")

    if show:
        plt.show()

    plt.close(fig)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("csv", nargs="+")
    ap.add_argument("--show", action="store_true")
    args = ap.parse_args()

    for path in args.csv:
        plot_one(path, show=args.show)


if __name__ == "__main__":
    main()
