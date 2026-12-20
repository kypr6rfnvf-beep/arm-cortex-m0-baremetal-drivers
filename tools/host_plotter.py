#!/usr/bin/env python3
"""
Real-time Time-Domain & FFT Spectrum Host Plotter for NUC140 UART1 ADC stream.

Reads newline-delimited 12-bit ADC samples ("XXXX\r\n", 0..4095) from UART1
at 115200 baud (Fs = 1000 Hz) and plots:
  1. Time-domain waveform
  2. Single-sided FFT magnitude spectrum (0 .. Fs/2)

Dependencies:
    pip install pyserial numpy matplotlib

Usage:
    python3 tools/host_plotter.py --port /dev/cu.usbserial-XXXX
    python3 tools/host_plotter.py --simulate
"""

from __future__ import annotations

import argparse
from collections import deque
import sys
import threading
import time
from typing import Optional


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Live Time-Domain + FFT host plotter for NUC140 UART1 ADC stream."
    )
    parser.add_argument(
        "-p",
        "--port",
        type=str,
        default=None,
        help="Serial port (e.g. /dev/cu.usbserial-0001 or COM3). Auto-detects if omitted.",
    )
    parser.add_argument(
        "-b",
        "--baud",
        type=int,
        default=115200,
        help="UART baud rate (default: 115200).",
    )
    parser.add_argument(
        "--fs",
        type=float,
        default=1000.0,
        help="ADC sample rate in Hz (default: 1000.0).",
    )
    parser.add_argument(
        "-n",
        "--window",
        type=int,
        default=512,
        help="Number of samples in time window and FFT (default: 512).",
    )
    parser.add_argument(
        "--units",
        choices=("counts", "volts"),
        default="counts",
        help="Y-axis units: raw ADC counts (0..4095) or volts (default: counts).",
    )
    parser.add_argument(
        "--vref",
        type=float,
        default=3.3,
        help="ADC reference voltage used when --units volts (default: 3.3).",
    )
    parser.add_argument(
        "--keep-dc",
        action="store_true",
        help="Keep DC component (mean) before FFT instead of subtracting mean.",
    )
    parser.add_argument(
        "--db",
        action="store_true",
        help="Plot FFT magnitude in dB (20*log10) instead of linear amplitude.",
    )
    parser.add_argument(
        "--fps",
        type=float,
        default=25.0,
        help="Plot refresh rate in frames per second (default: 25.0).",
    )
    parser.add_argument(
        "--simulate",
        action="store_true",
        help="Run with a simulated 1000 Hz ADC signal (no hardware required).",
    )
    return parser.parse_args()


def auto_detect_port() -> str:
    from serial.tools import list_ports

    ports = list(list_ports.comports())
    if not ports:
        raise RuntimeError(
            "No serial ports found. Plug in your USB-UART adapter or pass --port."
        )

    preferred_keywords = ("usb", "uart", "cp210", "ch340", "ftdi", "nulink", "acm")
    for p in ports:
        desc = f"{p.device} {p.description} {p.manufacturer or ''}".lower()
        if any(kw in desc for kw in preferred_keywords):
            return p.device

    return ports[0].device


class SampleStream:
    """Thread-safe ring buffer fed by either a serial port or a signal simulator."""

    def __init__(self, maxlen: int) -> None:
        self._buf: deque[int] = deque(maxlen=maxlen)
        self._lock = threading.Lock()
        self._stop_event = threading.Event()
        self._thread: Optional[threading.Thread] = None
        self._total_samples = 0
        self._bad_lines = 0
        self._error: Optional[str] = None

    def start_serial(self, port: str, baud: int) -> None:
        import serial

        ser = serial.Serial(port=port, baudrate=baud, timeout=0.1)
        # Flush stale partial bytes sitting in the OS RX buffer at startup.
        ser.reset_input_buffer()

        def _reader() -> None:
            try:
                while not self._stop_event.is_set():
                    raw = ser.readline()
                    if not raw:
                        continue
                    text = raw.decode("ascii", errors="ignore").strip()
                    if not text:
                        continue
                    try:
                        val = int(text)
                    except ValueError:
                        with self._lock:
                            self._bad_lines += 1
                        continue
                    if 0 <= val <= 4095:
                        with self._lock:
                            self._buf.append(val)
                            self._total_samples += 1
                    else:
                        with self._lock:
                            self._bad_lines += 1
            except Exception as exc:  # pragma: no cover - hardware runtime error
                with self._lock:
                    self._error = str(exc)
            finally:
                ser.close()

        self._thread = threading.Thread(target=_reader, daemon=True)
        self._thread.start()

    def start_simulator(self, fs: float) -> None:
        import math
        import random

        def _sim() -> None:
            phase1 = 0.0
            phase2 = 0.0
            dt = 1.0 / fs
            batch = max(1, int(fs / 50.0))  # ~20 ms chunks
            next_tick = time.perf_counter()
            while not self._stop_event.is_set():
                chunk = []
                for _ in range(batch):
                    # 50 Hz fundamental + 180 Hz harmonic + small noise around mid-scale
                    sample_f = (
                        2048.0
                        + 900.0 * math.sin(2.0 * math.pi * 50.0 * phase1)
                        + 300.0 * math.sin(2.0 * math.pi * 180.0 * phase2)
                        + random.gauss(0.0, 12.0)
                    )
                    phase1 += dt
                    phase2 += dt
                    chunk.append(max(0, min(4095, int(round(sample_f)))))
                with self._lock:
                    self._buf.extend(chunk)
                    self._total_samples += len(chunk)
                next_tick += batch * dt
                sleep_s = next_tick - time.perf_counter()
                if sleep_s > 0:
                    time.sleep(sleep_s)

        self._thread = threading.Thread(target=_sim, daemon=True)
        self._thread.start()

    def snapshot(self) -> tuple[list[int], int, int, Optional[str]]:
        with self._lock:
            return list(self._buf), self._total_samples, self._bad_lines, self._error

    def stop(self) -> None:
        self._stop_event.set()
        if self._thread is not None:
            self._thread.join(timeout=1.0)


def main() -> int:
    args = parse_args()

    try:
        import matplotlib.animation as animation
        import matplotlib.pyplot as plt
        import numpy as np
        if not args.simulate:
            import serial  # noqa: F401
    except ImportError as exc:
        print(
            f"Missing dependency ({exc}). Install required packages with:\n"
            "    python3 -m pip install pyserial numpy matplotlib",
            file=sys.stderr,
        )
        return 1

    if args.window < 16:
        print("--window must be at least 16.", file=sys.stderr)
        return 1

    stream = SampleStream(maxlen=args.window)
    if args.simulate:
        source_label = f"Simulated ADC ({args.fs:.0f} Hz)"
        stream.start_simulator(args.fs)
    else:
        try:
            port = args.port or auto_detect_port()
            stream.start_serial(port, args.baud)
        except Exception as exc:
            print(f"Failed to open serial port: {exc}", file=sys.stderr)
            return 1
        source_label = f"{port} @ {args.baud} baud ({args.fs:.0f} Hz)"

    scale = (args.vref / 4095.0) if args.units == "volts" else 1.0
    unit_label = "V" if args.units == "volts" else "ADC Counts"

    n_win = args.window
    t_ms = np.arange(-n_win + 1, 1, dtype=np.float64) * (1000.0 / args.fs)
    freqs_hz = np.fft.rfftfreq(n_win, d=1.0 / args.fs)
    hann = np.hanning(n_win)
    hann_norm = np.sum(hann)

    fig, (ax_time, ax_fft) = plt.subplots(2, 1, figsize=(10, 7))
    fig.canvas.manager.set_window_title("NUC140 Live Time & FFT Plotter")

    (line_time,) = ax_time.plot([], [], lw=1.3, color="#1f77b4")
    ax_time.set_title(f"Time Domain — {source_label}")
    ax_time.set_xlabel("Time relative to latest sample (ms)")
    ax_time.set_ylabel(unit_label)
    ax_time.set_xlim(t_ms[0], t_ms[-1])
    if args.units == "volts":
        ax_time.set_ylim(-0.05 * args.vref, 1.05 * args.vref)
    else:
        ax_time.set_ylim(-100, 4200)
    ax_time.grid(True, alpha=0.3)
    time_stats = ax_time.text(
        0.01,
        0.96,
        "Waiting for samples...",
        transform=ax_time.transAxes,
        va="top",
        fontsize=9,
        bbox={"boxstyle": "round", "facecolor": "white", "alpha": 0.8},
    )

    (line_fft,) = ax_fft.plot([], [], lw=1.3, color="#d62728")
    (peak_marker,) = ax_fft.plot([], [], "o", color="#111111", markersize=5)
    ax_fft.set_title(f"FFT Magnitude Spectrum (N={n_win}, Δf={args.fs / n_win:.2f} Hz)")
    ax_fft.set_xlabel("Frequency (Hz)")
    ax_fft.set_ylabel(f"Magnitude ({'dB' if args.db else unit_label})")
    ax_fft.set_xlim(0.0, args.fs / 2.0)
    ax_fft.grid(True, alpha=0.3)
    fft_stats = ax_fft.text(
        0.99,
        0.96,
        "",
        transform=ax_fft.transAxes,
        ha="right",
        va="top",
        fontsize=9,
        bbox={"boxstyle": "round", "facecolor": "white", "alpha": 0.8},
    )

    rate_state = {"last_time": time.perf_counter(), "last_count": 0, "rx_hz": 0.0}

    def update(_frame: int):
        samples, total, bad_lines, err = stream.snapshot()
        if err:
            time_stats.set_text(f"Serial error: {err}")
            return line_time, line_fft, peak_marker, time_stats, fft_stats

        now = time.perf_counter()
        dt = now - rate_state["last_time"]
        if dt >= 0.5:
            rate_state["rx_hz"] = (total - rate_state["last_count"]) / dt
            rate_state["last_time"] = now
            rate_state["last_count"] = total

        if len(samples) < 2:
            return line_time, line_fft, peak_marker, time_stats, fft_stats

        y = np.asarray(samples, dtype=np.float64) * scale
        t_cur = t_ms[-len(y) :]
        line_time.set_data(t_cur, y)

        mean_val = float(np.mean(y))
        vmin = float(np.min(y))
        vmax = float(np.max(y))
        vpp = vmax - vmin
        time_stats.set_text(
            f"RX: {rate_state['rx_hz']:.1f} Hz | Total: {total} | "
            f"Mean: {mean_val:.2f} | Min/Max: {vmin:.2f}/{vmax:.2f} | Vpp: {vpp:.2f} | Bad: {bad_lines}"
        )

        if len(y) == n_win:
            sig = y if args.keep_dc else (y - mean_val)
            spec = np.fft.rfft(sig * hann)
            mag = np.abs(spec) * (2.0 / hann_norm)
            mag[0] *= 0.5
            if n_win % 2 == 0:
                mag[-1] *= 0.5

            if args.db:
                eps = 1e-9
                y_fft = 20.0 * np.log10(np.maximum(mag, eps))
                ax_fft.set_ylim(-80.0, max(10.0, float(np.max(y_fft)) + 6.0))
            else:
                y_fft = mag
                top = float(np.max(y_fft))
                ax_fft.set_ylim(0.0, max(1.0 if args.units == "counts" else 0.05, top * 1.15))

            line_fft.set_data(freqs_hz, y_fft)

            # Skip DC bin (index 0) when finding dominant AC peak unless keep-dc is set.
            start_idx = 0 if args.keep_dc else 1
            peak_idx = start_idx + int(np.argmax(y_fft[start_idx:]))
            peak_freq = float(freqs_hz[peak_idx])
            peak_val = float(y_fft[peak_idx])
            peak_marker.set_data([peak_freq], [peak_val])
            peak_unit = "dB" if args.db else unit_label
            fft_stats.set_text(f"Peak: {peak_freq:.1f} Hz ({peak_val:.2f} {peak_unit})")

        return line_time, line_fft, peak_marker, time_stats, fft_stats

    interval_ms = max(10, int(round(1000.0 / args.fps)))
    ani = animation.FuncAnimation(
        fig,
        update,
        interval=interval_ms,
        blit=False,
        cache_frame_data=False,
    )
    # Keep reference alive until window closes.
    _ = ani

    plt.tight_layout()
    try:
        plt.show()
    finally:
        stream.stop()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
