"""
UART Live DSP Voltage & Filter Studio (Zero External Dependencies)
=================================================================
Reads 12-bit ADC lines ("2048\\r\\n") from a macOS/POSIX UART port (/dev/cu.*),
converts them to Volts, streams them to a live dual-screen browser dashboard:
  - Top Screen:    Real-world Raw Signal in Volts + Raw FFT Spectrum
  - Bottom Screen: Filtered Waveform in Volts + Filtered FFT + Exact C Coefficients (Q15 / Q29)

Usage:
  python3 uart_dsp_studio.py
"""

import collections
import glob
import http.server
import json
import math
import os
import random
import socketserver
import termios
import threading
import time
import urllib.parse
import webbrowser


# ---------------------------------------------------------------------------
# Serial Port Reader (Native POSIX termios - no pyserial required)
# ---------------------------------------------------------------------------

BAUD_MAP = {
    9600: termios.B9600,
    19200: termios.B19200,
    38400: termios.B38400,
    57600: termios.B57600,
    115200: termios.B115200,
    230400: termios.B230400,
}


def list_serial_ports() -> list[str]:
    patterns = ["/dev/cu.usb*", "/dev/cu.SLAB*", "/dev/cu.wch*", "/dev/ttyUSB*", "/dev/ttyACM*"]
    ports = []
    for pat in patterns:
        ports.extend(sorted(glob.glob(pat)))
    # De-duplicate preserving order
    seen = set()
    unique = []
    for p in ports:
        if p not in seen:
            seen.add(p)
            unique.append(p)
    return unique


class SerialHub:
    def __init__(self, max_samples: int = 2048):
        self.lock = threading.Lock()
        self.samples = collections.deque(maxlen=max_samples)
        self.seq = 0
        self.mode = "idle"  # "idle" | "uart" | "demo"
        self.port = ""
        self.baud = 115200
        self.status_msg = "Disconnected (select a UART port or start Demo Signal)"
        self.rx_rate_hz = 0.0
        self._stop_evt = threading.Event()
        self._thread = None
        self._demo_fs = 1000.0
        self._demo_sig_f = 5.0
        self._demo_hum_f = 50.0
        self._demo_hum_amp = 0.35
        self._demo_noise = 0.08
        self._demo_spikes = True

    def stop(self):
        self._stop_evt.set()
        if self._thread and self._thread.is_alive():
            self._thread.join(timeout=1.0)
        self._thread = None
        with self.lock:
            self.mode = "idle"
            self.rx_rate_hz = 0.0
            self.status_msg = "Stopped"

    def start_uart(self, port: str, baud: int):
        self.stop()
        if baud not in BAUD_MAP:
            with self.lock:
                self.status_msg = f"Unsupported baud rate: {baud}"
            return False
        self._stop_evt.clear()
        self.port = port
        self.baud = baud
        with self.lock:
            self.samples.clear()
            self.seq = 0
            self.mode = "uart"
            self.status_msg = f"Connecting to {port} @ {baud} baud..."
        self._thread = threading.Thread(target=self._uart_loop, daemon=True)
        self._thread.start()
        return True

    def start_demo(self, fs: float = 1000.0):
        self.stop()
        self._stop_evt.clear()
        self._demo_fs = fs
        with self.lock:
            self.samples.clear()
            self.seq = 0
            self.mode = "demo"
            self.status_msg = f"Demo Signal running ({int(fs)} Hz simulated ADC7)"
        self._thread = threading.Thread(target=self._demo_loop, daemon=True)
        self._thread.start()

    def push_pasted(self, values: list[int]):
        self.stop()
        with self.lock:
            self.samples.clear()
            self.seq = 0
            self.mode = "paste"
            for v in values:
                self.samples.append(max(0, min(4095, int(v))))
                self.seq += 1
            self.status_msg = f"Loaded {len(values)} pasted ADC samples"

    def _uart_loop(self):
        fd = -1
        try:
            fd = os.open(self.port, os.O_RDONLY | os.O_NOCTTY | os.O_NONBLOCK)
            attrs = termios.tcgetattr(fd)
            # Raw 8N1 serial setup
            attrs[0] &= ~(termios.IGNBRK | termios.BRKINT | termios.PARMRK |
                          termios.ISTRIP | termios.INLCR | termios.IGNCR |
                          termios.ICRNL | termios.IXON)
            attrs[1] &= ~termios.OPOST
            attrs[2] &= ~(termios.CSIZE | termios.PARENB | termios.CSTOPB)
            attrs[2] |= (termios.CS8 | termios.CREAD | termios.CLOCAL)
            attrs[3] &= ~(termios.ECHO | termios.ECHONL | termios.ICANON |
                          termios.ISIG | termios.IEXTEN)
            baud_const = BAUD_MAP[self.baud]
            attrs[4] = baud_const
            attrs[5] = baud_const
            attrs[6][termios.VMIN] = 0
            attrs[6][termios.VTIME] = 1
            termios.tcsetattr(fd, termios.TCSANOW, attrs)
            termios.tcflush(fd, termios.TCIFLUSH)

            with self.lock:
                self.status_msg = f"Connected: {self.port} @ {self.baud} baud"

            buf = bytearray()
            rate_t0 = time.monotonic()
            rate_cnt = 0

            while not self._stop_evt.is_set():
                try:
                    chunk = os.read(fd, 1024)
                except BlockingIOError:
                    time.sleep(0.005)
                    continue

                if not chunk:
                    time.sleep(0.005)
                    continue

                buf.extend(chunk)
                while b"\n" in buf:
                    nl = buf.index(b"\n")
                    line = bytes(buf[:nl]).strip()
                    del buf[: nl + 1]
                    if not line:
                        continue
                    # Accept either "2048" or "2048,..." (takes first column if CSV)
                    first_tok = line.split(b",")[0].strip()
                    try:
                        val = int(first_tok)
                    except ValueError:
                        continue
                    if 0 <= val <= 4095:
                        with self.lock:
                            self.samples.append(val)
                            self.seq += 1
                        rate_cnt += 1

                now = time.monotonic()
                if now - rate_t0 >= 0.5:
                    hz = rate_cnt / (now - rate_t0)
                    with self.lock:
                        self.rx_rate_hz = hz
                    rate_t0 = now
                    rate_cnt = 0

        except Exception as exc:
            with self.lock:
                self.mode = "idle"
                self.status_msg = f"UART error: {exc}"
        finally:
            if fd >= 0:
                try:
                    os.close(fd)
                except OSError:
                    pass

    def _demo_loop(self):
        rng = random.Random(7)
        i = 0
        t_start = time.monotonic()
        while not self._stop_evt.is_set():
            fs = self._demo_fs
            # Emit batches every ~20 ms matching real-time sample rate
            batch = max(1, int(fs * 0.02))
            vals = []
            for _ in range(batch):
                t = i / fs
                # Simulate potentiometer @ ~1.65V + 5 Hz movement + 50 Hz hum + noise + rare spike
                volts = (1.65
                         + 0.45 * math.sin(2.0 * math.pi * self._demo_sig_f * t)
                         + self._demo_hum_amp * math.sin(2.0 * math.pi * self._demo_hum_f * t)
                         + rng.gauss(0.0, self._demo_noise))
                if self._demo_spikes and (i % int(fs * 0.65) == 37):
                    volts += 1.35
                raw = max(0, min(4095, int(round(volts * 4096.0 / 3.3))))
                vals.append(raw)
                i += 1
            with self.lock:
                for v in vals:
                    self.samples.append(v)
                    self.seq += 1
                self.rx_rate_hz = fs
            next_t = t_start + (i / fs)
            sleep_s = next_t - time.monotonic()
            if sleep_s > 0:
                time.sleep(min(0.05, sleep_s))

    def snapshot(self, limit: int = 512) -> dict:
        with self.lock:
            data = list(self.samples)[-limit:]
            return {
                "mode": self.mode,
                "status": self.status_msg,
                "seq": self.seq,
                "rx_hz": round(self.rx_rate_hz, 1),
                "samples": data,
            }


HUB = SerialHub()


# ---------------------------------------------------------------------------
# Embedded Dual-Screen HTML Dashboard
# ---------------------------------------------------------------------------

HTML_PAGE = r"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width, initial-scale=1" />
<title>Nuvoton UART Live Voltage &amp; DSP Filter Studio</title>
<style>
  :root {
    --bg: #0f172a;
    --card: #1e293b;
    --card2: #0b1220;
    --border: #334155;
    --text: #f1f5f9;
    --muted: #94a3b8;
    --blue: #38bdf8;
    --green: #34d399;
    --amber: #fbbf24;
    --red: #f87171;
  }
  * { box-sizing: border-box; }
  body {
    margin: 0; padding: 14px;
    background: var(--bg); color: var(--text);
    font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
    font-size: 13px;
  }
  .wrap { max-width: 1180px; margin: 0 auto; display: grid; grid-template-columns: minmax(0, 1fr); gap: 12px; }
  .card {
    background: var(--card); border: 1px solid var(--border);
    border-radius: 10px; padding: 12px 14px; min-width: 0;
  }
  .row { display: flex; flex-wrap: wrap; align-items: center; gap: 10px; }
  .between { justify-content: space-between; }
  h1 { margin: 0; font-size: 17px; }
  h2 { margin: 0; font-size: 14px; font-weight: 600; }
  .muted { color: var(--muted); font-size: 12px; }
  .mono { font-family: ui-monospace, SFMono-Regular, Menlo, monospace; }
  select, input[type="number"], button, textarea {
    background: var(--card2); color: var(--text);
    border: 1px solid var(--border); border-radius: 6px;
    padding: 5px 8px; font-size: 12px;
  }
  button { cursor: pointer; font-weight: 500; }
  button:hover { border-color: var(--blue); }
  button.primary { background: #0284c7; border-color: #0284c7; color: #fff; }
  button.primary:hover { background: #0369a1; }
  .pill {
    display: inline-block; padding: 3px 8px; border-radius: 999px;
    background: var(--card2); border: 1px solid var(--border); font-size: 12px;
  }
  .stats { display: grid; grid-template-columns: repeat(auto-fit, minmax(125px, 1fr)); gap: 8px; margin-top: 8px; }
  .stat { background: var(--card2); border: 1px solid var(--border); border-radius: 6px; padding: 6px 9px; }
  .stat .k { color: var(--muted); font-size: 11px; }
  .stat .v { font-size: 15px; font-weight: 600; margin-top: 2px; font-variant-numeric: tabular-nums; }
  .plots { display: grid; grid-template-columns: 2fr 1fr; gap: 10px; margin-top: 10px; }
  @media (max-width: 860px) { .plots { grid-template-columns: 1fr; } }
  canvas { width: 100%; display: block; background: var(--card2); border: 1px solid var(--border); border-radius: 6px; }
  .controls { display: grid; grid-template-columns: repeat(4, minmax(0, 1fr)); gap: 10px; margin-top: 10px; }
  @media (max-width: 860px) { .controls { grid-template-columns: repeat(2, minmax(0, 1fr)); } }
  @media (max-width: 520px) { .controls { grid-template-columns: 1fr; } }
  .ctrl { min-width: 0; }
  .ctrl label { display: block; color: var(--muted); font-size: 11px; margin-bottom: 3px; }
  input[type="range"] { width: 100%; accent-color: var(--blue); }
  pre {
    margin: 0; padding: 10px; border-radius: 6px;
    background: var(--card2); border: 1px solid var(--border);
    max-width: 100%; overflow-x: auto; font-size: 12px; line-height: 1.45;
  }
  details summary { cursor: pointer; color: var(--muted); font-size: 12px; }
</style>
</head>
<body>
<div class="wrap">
  <!-- Connection Bar -->
  <div class="card">
    <div class="row between">
      <div>
        <h1>Nuvoton UART Live Voltage &amp; DSP Filter Studio</h1>
        <div class="muted">Real-world ADC signal in Volts (Top) &rarr; Filtered waveform + Q15/Q29 C coefficients (Bottom)</div>
      </div>
      <span id="statusPill" class="pill mono">Connecting...</span>
    </div>

    <div class="row" style="margin-top: 10px;">
      <label class="muted">Port:
        <select id="portSelect"></select>
      </label>
      <button id="btnRefreshPorts">Refresh</button>

      <label class="muted">Baud:
        <select id="baudSelect">
          <option value="9600">9600</option>
          <option value="115200" selected>115200</option>
          <option value="230400">230400</option>
        </select>
      </label>

      <button id="btnConnect" class="primary">Connect UART</button>
      <button id="btnDemo">Demo Signal (No Board)</button>
      <button id="btnStop">Stop</button>

      <label class="muted">Vref (V):
        <input id="vrefInput" type="number" step="0.1" min="1.0" max="5.5" value="3.3" style="width: 64px;" />
      </label>
      <label class="muted">Sample Rate fs (Hz):
        <input id="fsInput" type="number" step="10" min="10" max="10000" value="1000" style="width: 74px;" />
      </label>
      <label class="muted" style="display:flex;align-items:center;gap:4px;">
        <input id="pauseCheck" type="checkbox" /> Freeze Display
      </label>
    </div>

    <details style="margin-top: 8px;">
      <summary>Or paste raw UART ADC lines manually (e.g., from serial monitor)</summary>
      <div class="row" style="margin-top: 6px;">
        <textarea id="pasteBox" rows="2" style="flex:1;min-width:240px;" placeholder="Paste ADC values like: 2048, 2051, 1998 ... or newline-separated"></textarea>
        <button id="btnLoadPaste">Load Samples</button>
      </div>
    </details>
  </div>

  <!-- TOP SCREEN: Raw Real-World Signal in Volts -->
  <div class="card">
    <div class="row between">
      <h2>Top Screen &mdash; Real-World Raw Signal (Volts)</h2>
      <div class="row muted">
        <span style="color:var(--blue);">&#9644; Raw Voltage</span>
        <span id="rxRate" class="mono">0.0 Hz</span>
      </div>
    </div>

    <div class="stats">
      <div class="stat"><div class="k">Latest Voltage</div><div id="stLatestV" class="v mono">-- V</div></div>
      <div class="stat"><div class="k">Latest ADC (12-bit)</div><div id="stLatestRaw" class="v mono">--</div></div>
      <div class="stat"><div class="k">Raw Mean</div><div id="stRawMean" class="v mono">-- V</div></div>
      <div class="stat"><div class="k">Raw Noise (Pk-Pk)</div><div id="stRawPk" class="v mono">-- mV</div></div>
    </div>

    <div class="plots">
      <canvas id="rawTimeCanvas" style="height: 200px;"></canvas>
      <canvas id="rawFftCanvas" style="height: 200px;"></canvas>
    </div>
  </div>

  <!-- BOTTOM SCREEN: Filtered Waveform in Volts + C Coefficients -->
  <div class="card">
    <div class="row between">
      <h2>Bottom Screen &mdash; Filtered Waveform (Volts) &amp; Coefficients</h2>
      <div class="row muted">
        <span style="color:var(--blue);opacity:0.65;">&#9644; Raw</span>
        <span style="color:var(--green);">&#9644; Filtered</span>
      </div>
    </div>

    <div class="controls">
      <div class="ctrl">
        <label>Main Filter</label>
        <select id="filterType" style="width:100%;">
          <option value="ema">1st-Order EMA (IIR)</option>
          <option value="ma">Moving Average (Boxcar FIR)</option>
          <option value="butter" selected>2nd-Order Butterworth (IIR)</option>
          <option value="notch">Notch / Band-Stop (IIR)</option>
          <option value="fir">Linear-Phase FIR (Hamming)</option>
        </select>
      </div>

      <div class="ctrl" style="display:flex;align-items:flex-end;padding-bottom:4px;">
        <label style="display:flex;align-items:center;gap:6px;cursor:pointer;color:var(--text);font-size:12px;">
          <input id="preMedian" type="checkbox" /> Pre-stage: 3-pt Median (Kill Spikes)
        </label>
      </div>

      <div class="ctrl" id="p1Wrap">
        <label id="p1Label">Cutoff fc: <span id="p1Val" class="mono">20 Hz</span></label>
        <input id="p1Slider" type="range" min="1" max="400" value="20" />
      </div>

      <div class="ctrl" id="p2Wrap" style="display:none;">
        <label id="p2Label">Q / Taps: <span id="p2Val" class="mono">10</span></label>
        <input id="p2Slider" type="range" min="1" max="61" value="10" />
      </div>
    </div>

    <div class="stats">
      <div class="stat"><div class="k">Filtered Voltage</div><div id="stFiltV" class="v mono" style="color:var(--green);">-- V</div></div>
      <div class="stat"><div class="k">Filtered Noise (Pk-Pk)</div><div id="stFiltPk" class="v mono">-- mV</div></div>
      <div class="stat"><div class="k">Noise Reduction</div><div id="stNoiseRed" class="v mono">--</div></div>
      <div class="stat"><div class="k">Filter Note</div><div id="stNote" class="v mono" style="font-size:12px;">--</div></div>
    </div>

    <div class="plots">
      <canvas id="filtTimeCanvas" style="height: 210px;"></canvas>
      <canvas id="filtFftCanvas" style="height: 210px;"></canvas>
    </div>

    <div style="margin-top: 12px;">
      <div class="row between" style="margin-bottom: 6px;">
        <h2 id="coeffTitle">Fixed-Point C Coefficients (Ready for Nuvoton NUC140)</h2>
        <button id="btnCopyCoeff">Copy C Code</button>
      </div>
      <pre id="coeffBox" class="mono"></pre>
    </div>
  </div>
</div>

<script>
const el = (id) => document.getElementById(id);

const paramState = {
  alpha: 0.08,
  maN: 20,
  butterFc: 20,
  notchF0: 50,
  notchQ: 10,
  firFc: 30,
  firTaps: 31,
};

let latestSamples = [];

async function refreshPorts() {
  const res = await fetch('/api/ports');
  const data = await res.json();
  const sel = el('portSelect');
  const prev = sel.value;
  sel.innerHTML = '';
  if (data.ports.length === 0) {
    const opt = document.createElement('option');
    opt.value = '';
    opt.textContent = '(No /dev/cu.usb* detected)';
    sel.appendChild(opt);
  } else {
    for (const p of data.ports) {
      const opt = document.createElement('option');
      opt.value = p;
      opt.textContent = p;
      sel.appendChild(opt);
    }
    if (prev && data.ports.includes(prev)) sel.value = prev;
  }
}

el('btnRefreshPorts').onclick = refreshPorts;
el('btnConnect').onclick = async () => {
  const port = el('portSelect').value;
  const baud = Number(el('baudSelect').value);
  if (!port) { alert('No USB-UART port detected. Plug in your adapter or click Demo Signal.'); return; }
  await fetch(`/api/connect?port=${encodeURIComponent(port)}&baud=${baud}`);
};
el('btnDemo').onclick = async () => {
  const fs = Number(el('fsInput').value) || 1000;
  await fetch(`/api/demo?fs=${fs}`);
};
el('btnStop').onclick = async () => { await fetch('/api/stop'); };
el('btnLoadPaste').onclick = async () => {
  const txt = el('pasteBox').value;
  const res = await fetch('/api/paste', { method: 'POST', body: txt });
  const info = await res.json();
  if (!info.loaded) {
    alert('No valid ADC numbers found in the paste box.');
    return;
  }
  el('pauseCheck').checked = false;
  const dataRes = await fetch('/api/data');
  const d = await dataRes.json();
  el('statusPill').textContent = d.status;
  el('rxRate').textContent = `${d.rx_hz} samples/s`;
  latestSamples = d.samples;
  render();
};
el('btnCopyCoeff').onclick = async () => {
  await navigator.clipboard.writeText(el('coeffBox').textContent);
  el('btnCopyCoeff').textContent = 'Copied!';
  setTimeout(() => (el('btnCopyCoeff').textContent = 'Copy C Code'), 1200);
};

function syncParamUI() {
  const ft = el('filterType').value;
  const fs = Math.max(10, Number(el('fsInput').value) || 1000);
  const maxFc = Math.max(5, Math.floor(fs * 0.42));
  const p1 = el('p1Slider'), p2 = el('p2Slider');
  el('p2Wrap').style.display = 'none';

  if (ft === 'ema') {
    el('p1Label').innerHTML = `Alpha (&alpha;): <span id="p1Val" class="mono">${paramState.alpha.toFixed(3)}</span>`;
    p1.min = 0.005; p1.max = 0.5; p1.step = 0.005; p1.value = paramState.alpha;
  } else if (ft === 'ma') {
    el('p1Label').innerHTML = `Window N: <span id="p1Val" class="mono">${paramState.maN}</span>`;
    p1.min = 2; p1.max = 100; p1.step = 1; p1.value = paramState.maN;
  } else if (ft === 'butter') {
    paramState.butterFc = Math.min(paramState.butterFc, maxFc);
    el('p1Label').innerHTML = `Cutoff fc: <span id="p1Val" class="mono">${paramState.butterFc} Hz</span>`;
    p1.min = 1; p1.max = maxFc; p1.step = 1; p1.value = paramState.butterFc;
  } else if (ft === 'notch') {
    paramState.notchF0 = Math.min(paramState.notchF0, maxFc);
    el('p1Label').innerHTML = `Notch f0: <span id="p1Val" class="mono">${paramState.notchF0} Hz</span>`;
    p1.min = 5; p1.max = maxFc; p1.step = 1; p1.value = paramState.notchF0;
    el('p2Wrap').style.display = 'block';
    el('p2Label').innerHTML = `Q factor: <span id="p2Val" class="mono">${paramState.notchQ}</span>`;
    p2.min = 1; p2.max = 35; p2.step = 1; p2.value = paramState.notchQ;
  } else if (ft === 'fir') {
    paramState.firFc = Math.min(paramState.firFc, maxFc);
    el('p1Label').innerHTML = `Cutoff fc: <span id="p1Val" class="mono">${paramState.firFc} Hz</span>`;
    p1.min = 1; p1.max = maxFc; p1.step = 1; p1.value = paramState.firFc;
    el('p2Wrap').style.display = 'block';
    el('p2Label').innerHTML = `Taps (odd): <span id="p2Val" class="mono">${paramState.firTaps}</span>`;
    p2.min = 9; p2.max = 71; p2.step = 2; p2.value = paramState.firTaps;
  }
}

el('p1Slider').oninput = () => {
  const ft = el('filterType').value;
  const v = Number(el('p1Slider').value);
  if (ft === 'ema') { paramState.alpha = v; el('p1Val').textContent = v.toFixed(3); }
  if (ft === 'ma') { paramState.maN = v; el('p1Val').textContent = v; }
  if (ft === 'butter') { paramState.butterFc = v; el('p1Val').textContent = `${v} Hz`; }
  if (ft === 'notch') { paramState.notchF0 = v; el('p1Val').textContent = `${v} Hz`; }
  if (ft === 'fir') { paramState.firFc = v; el('p1Val').textContent = `${v} Hz`; }
  render();
};
el('p2Slider').oninput = () => {
  const ft = el('filterType').value;
  const v = Number(el('p2Slider').value);
  if (ft === 'notch') { paramState.notchQ = v; el('p2Val').textContent = v; }
  if (ft === 'fir') { paramState.firTaps = v; el('p2Val').textContent = v; }
  render();
};
el('filterType').onchange = () => { syncParamUI(); render(); };
el('preMedian').onchange = render;
el('vrefInput').oninput = render;
el('fsInput').onchange = () => { syncParamUI(); render(); };

function toQ(val, fracBits) {
  const scale = Math.pow(2, fracBits);
  return Math.round(val * scale);
}

function median3(arr) {
  const out = new Array(arr.length);
  for (let i = 0; i < arr.length; i++) {
    const a = arr[Math.max(0, i - 2)];
    const b = arr[Math.max(0, i - 1)];
    const c = arr[i];
    out[i] = a + b + c - Math.min(a, b, c) - Math.max(a, b, c);
  }
  return out;
}

function runBiquad(x, b0, b1, b2, a1, a2) {
  const y = new Array(x.length);
  let x1 = x[0], x2 = x[0], y1 = x[0], y2 = x[0];
  for (let i = 0; i < x.length; i++) {
    const x0 = x[i];
    const out = b0 * x0 + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
    y[i] = out;
    x2 = x1; x1 = x0; y2 = y1; y1 = out;
  }
  return y;
}

function filterAndCoeffs(volts, fs) {
  const pre = el('preMedian').checked ? median3(volts) : volts;
  const ft = el('filterType').value;
  let filt = pre;
  let note = '--';
  let cText = '';

  if (ft === 'ema') {
    const a = paramState.alpha;
    filt = new Array(pre.length);
    let y = pre[0];
    for (let i = 0; i < pre.length; i++) { y = y + a * (pre[i] - y); filt[i] = y; }
    const fcEst = (a * fs) / (2 * Math.PI);
    const aq15 = Math.max(1, Math.min(32767, toQ(a, 15)));
    note = `fc ≈ ${fcEst.toFixed(1)} Hz | 0% overshoot`;
    cText =
`// 1st-Order EMA (fs=${fs} Hz, alpha=${a.toFixed(4)}, fc≈${fcEst.toFixed(1)} Hz)
#define EMA_ALPHA_Q15  ${aq15}  // round(${a.toFixed(4)} * 32768)

// Float C:   y += ${a.toFixed(5)}f * (x - y);
// Fixed Q15: state_q30 += (int64_t)EMA_ALPHA_Q15 * (((int64_t)x_q15 << 15) - state_q30) >> 15;`;
  } else if (ft === 'ma') {
    const N = paramState.maN;
    filt = new Array(pre.length);
    for (let i = 0; i < pre.length; i++) {
      let s = 0, c = Math.min(N, i + 1);
      for (let k = 0; k < c; k++) s += pre[i - k];
      filt[i] = s / c;
    }
    note = `Null at ${(fs / N).toFixed(1)} Hz | Linear phase`;
    cText =
`// Moving Average (Boxcar FIR, fs=${fs} Hz, N=${N})
#define MA_WINDOW_SIZE  ${N}U
// First exact frequency null at fs/N = ${(fs / N).toFixed(2)} Hz
// Delay = ${((N - 1) / 2).toFixed(1)} samples (${((((N - 1) / 2) / fs) * 1000).toFixed(1)} ms)`;
  } else if (ft === 'butter') {
    const fc = paramState.butterFc;
    const K = Math.tan((Math.PI * fc) / fs);
    const norm = 1 / (1 + Math.SQRT2 * K + K * K);
    const b0 = K * K * norm, b1 = 2 * b0, b2 = b0;
    const a1 = 2 * (K * K - 1) * norm, a2 = (1 - Math.SQRT2 * K + K * K) * norm;
    filt = runBiquad(pre, b0, b1, b2, a1, a2);
    note = `-40 dB/dec @ ${fc} Hz`;
    cText =
`// 2nd-Order Butterworth LPF (fs=${fs} Hz, fc=${fc} Hz) -> Q29 (for drivers/iir_filter.c)
static const iir_biquad_coeffs_t iir_butter2[1] = {{
    .b0 = ${toQ(b0, 29)},  // ${b0.toFixed(6)}f
    .b1 = ${toQ(b1, 29)},  // ${b1.toFixed(6)}f
    .b2 = ${toQ(b2, 29)},  // ${b2.toFixed(6)}f
    .a1 = ${toQ(a1, 29)},  // ${a1.toFixed(6)}f
    .a2 = ${toQ(a2, 29)}   // ${a2.toFixed(6)}f
}};`;
  } else if (ft === 'notch') {
    const f0 = paramState.notchF0, Q = paramState.notchQ;
    const w0 = (2 * Math.PI * f0) / fs;
    const alpha = Math.sin(w0) / (2 * Q);
    const a0 = 1 + alpha;
    const b0 = 1 / a0, b1 = (-2 * Math.cos(w0)) / a0, b2 = 1 / a0;
    const a1 = b1, a2 = (1 - alpha) / a0;
    filt = runBiquad(pre, b0, b1, b2, a1, a2);
    note = `Notch ${f0} Hz (Q=${Q})`;
    cText =
`// 2nd-Order Notch Filter (fs=${fs} Hz, f0=${f0} Hz, Q=${Q}) -> Q29 (for drivers/iir_filter.c)
static const iir_biquad_coeffs_t iir_notch[1] = {{
    .b0 = ${toQ(b0, 29)},  // ${b0.toFixed(6)}f
    .b1 = ${toQ(b1, 29)},  // ${b1.toFixed(6)}f
    .b2 = ${toQ(b2, 29)},  // ${b2.toFixed(6)}f
    .a1 = ${toQ(a1, 29)},  // ${a1.toFixed(6)}f
    .a2 = ${toQ(a2, 29)}   // ${a2.toFixed(6)}f
}};`;
  } else if (ft === 'fir') {
    const fc = paramState.firFc, taps = paramState.firTaps, M = taps - 1;
    const fcNorm = fc / fs;
    const h = new Array(taps);
    let hSum = 0;
    for (let i = 0; i < taps; i++) {
      const m = i - M / 2;
      const sinc = m === 0 ? 2 * fcNorm : Math.sin(2 * Math.PI * fcNorm * m) / (Math.PI * m);
      const win = 0.54 - 0.46 * Math.cos((2 * Math.PI * i) / M);
      h[i] = sinc * win;
      hSum += h[i];
    }
    for (let i = 0; i < taps; i++) h[i] /= hSum;
    filt = new Array(pre.length);
    for (let i = 0; i < pre.length; i++) {
      let acc = 0;
      for (let k = 0; k < taps; k++) acc += h[k] * pre[Math.max(0, i - k)];
      filt[i] = acc;
    }
    const hq = h.map((v) => toQ(v, 15));
    const qSum = hq.reduce((a, b) => a + b, 0);
    hq[Math.floor(taps / 2)] += 32768 - qSum;
    const firLines = [];
    for (let i = 0; i < hq.length; i += 8) {
      firLines.push('    ' + hq.slice(i, i + 8).join(', '));
    }
    note = `Linear phase | Delay ${(((M / 2) / fs) * 1000).toFixed(1)} ms`;
    cText =
`// ${taps}-Tap Hamming FIR LPF (fs=${fs} Hz, fc=${fc} Hz) -> Q15 (for drivers/fir.c)
static const int16_t fir_coeffs[${taps}] = {
${firLines.join(',\n')}
};`;
  }

  if (el('preMedian').checked) {
    cText = `// Pre-stage: Run 3-point Median on raw ADC sample (drivers/median_filter.c) before the filter below!\n` + cText;
  }
  return { filt, note, cText };
}

function computeFFT(arr) {
  const N = 256;
  const src = arr.slice(-N);
  while (src.length < N) src.unshift(src[0] || 0);
  const mean = src.reduce((a, b) => a + b, 0) / N;
  const re = new Float64Array(N), im = new Float64Array(N);
  for (let i = 0; i < N; i++) {
    const w = 0.5 * (1 - Math.cos((2 * Math.PI * i) / (N - 1)));
    re[i] = (src[i] - mean) * w;
  }
  for (let i = 1, j = 0; i < N; i++) {
    let bit = N >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { [re[i], re[j]] = [re[j], re[i]]; [im[i], im[j]] = [im[j], im[i]]; }
  }
  for (let len = 2; len <= N; len <<= 1) {
    const ang = (-2 * Math.PI) / len;
    const wr0 = Math.cos(ang), wi0 = Math.sin(ang);
    for (let i = 0; i < N; i += len) {
      let wr = 1, wi = 0;
      for (let j = 0; j < len / 2; j++) {
        const uR = re[i + j], uI = im[i + j];
        const vR = re[i + j + len / 2] * wr - im[i + j + len / 2] * wi;
        const vI = re[i + j + len / 2] * wi + im[i + j + len / 2] * wr;
        re[i + j] = uR + vR; im[i + j] = uI + vI;
        re[i + j + len / 2] = uR - vR; im[i + j + len / 2] = uI - vI;
        const nxt = wr * wr0 - wi * wi0;
        wi = wr * wi0 + wi * wr0; wr = nxt;
      }
    }
  }
  const mag = new Float64Array(N / 2);
  for (let i = 0; i < N / 2; i++) mag[i] = (2 * Math.hypot(re[i], im[i])) / (N * 0.5);
  return mag;
}

function sizeCanvas(canvas, cssH) {
  const dpr = window.devicePixelRatio || 1;
  const w = canvas.clientWidth || 400;
  canvas.width = Math.round(w * dpr);
  canvas.height = Math.round(cssH * dpr);
  const ctx = canvas.getContext('2d');
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  return { ctx, w, h: cssH };
}

function drawVoltagePlot(canvas, rawV, filtV, vref, fs, cssH) {
  const { ctx, w, h } = sizeCanvas(canvas, cssH);
  ctx.clearRect(0, 0, w, h);
  const padL = 44, padR = 10, padT = 10, padB = 20;
  const pw = w - padL - padR, ph = h - padT - padB;
  const toY = (v) => padT + ((vref - Math.max(0, Math.min(vref, v))) / vref) * ph;

  ctx.strokeStyle = '#1e293b'; ctx.lineWidth = 1;
  ctx.fillStyle = '#94a3b8'; ctx.font = '11px monospace';
  for (let k = 0; k <= 4; k++) {
    const v = (vref * k) / 4;
    const y = toY(v);
    ctx.beginPath(); ctx.moveTo(padL, y); ctx.lineTo(w - padR, y); ctx.stroke();
    ctx.fillText(`${v.toFixed(2)}V`, 4, y + 3);
  }

  const drawArr = (arr, color, lw, alpha) => {
    if (!arr || arr.length < 2) return;
    ctx.save(); ctx.strokeStyle = color; ctx.lineWidth = lw; ctx.globalAlpha = alpha;
    ctx.beginPath();
    for (let i = 0; i < arr.length; i++) {
      const x = padL + (i / (arr.length - 1)) * pw;
      const y = toY(arr[i]);
      if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
    }
    ctx.stroke(); ctx.restore();
  };

  if (filtV) {
    drawArr(rawV, '#38bdf8', 1.2, 0.4);
    drawArr(filtV, '#34d399', 2.2, 1.0);
  } else {
    drawArr(rawV, '#38bdf8', 1.8, 1.0);
  }
  ctx.fillStyle = '#94a3b8';
  ctx.fillText(`Window: ${((rawV.length / fs) * 1000).toFixed(0)} ms (${rawV.length} samples)`, padL, h - 4);
}

function drawFftPlot(canvas, mag, fs, color, cssH) {
  const { ctx, w, h } = sizeCanvas(canvas, cssH);
  ctx.clearRect(0, 0, w, h);
  const padL = 36, padR = 10, padT = 12, padB = 20;
  const pw = w - padL - padR, ph = h - padT - padB;

  let maxV = 0.05;
  for (let i = 1; i < mag.length; i++) if (mag[i] > maxV) maxV = mag[i];

  ctx.strokeStyle = '#1e293b'; ctx.lineWidth = 1;
  ctx.beginPath(); ctx.moveTo(padL, padT + ph); ctx.lineTo(w - padR, padT + ph); ctx.stroke();

  ctx.strokeStyle = color; ctx.lineWidth = 1.8;
  ctx.beginPath();
  for (let i = 1; i < mag.length; i++) {
    const x = padL + (i / (mag.length - 1)) * pw;
    const y = padT + (1 - Math.min(1, mag[i] / maxV)) * ph;
    if (i === 1) ctx.moveTo(x, y); else ctx.lineTo(x, y);
  }
  ctx.stroke();

  ctx.fillStyle = '#94a3b8'; ctx.font = '11px monospace';
  ctx.fillText(`FFT (0-${Math.round(fs / 2)} Hz)`, padL, padT + 10);
  ctx.fillText(`0`, padL, h - 4);
  ctx.fillText(`${Math.round(fs / 4)}Hz`, padL + pw * 0.45, h - 4);
  ctx.fillText(`${Math.round(fs / 2)}Hz`, w - 46, h - 4);
}

function statsFor(arr) {
  if (arr.length === 0) return { mean: 0, pk: 0, last: 0 };
  const tail = arr.slice(-128);
  let min = tail[0], max = tail[0], sum = 0;
  for (const v of tail) { if (v < min) min = v; if (v > max) max = v; sum += v; }
  return { mean: sum / tail.length, pk: max - min, last: tail[tail.length - 1] };
}

function render() {
  const vref = Math.max(0.5, Number(el('vrefInput').value) || 3.3);
  const fs = Math.max(10, Number(el('fsInput').value) || 1000);
  if (latestSamples.length === 0) {
    drawVoltagePlot(el('rawTimeCanvas'), [], null, vref, fs, 200);
    drawVoltagePlot(el('filtTimeCanvas'), [], [], vref, fs, 210);
    return;
  }

  const rawV = latestSamples.map((r) => (r * vref) / 4096.0);
  const { filt, note, cText } = filterAndCoeffs(rawV, fs);

  const rs = statsFor(rawV);
  const fsStats = statsFor(filt);
  el('stLatestV').textContent = `${rs.last.toFixed(3)} V`;
  el('stLatestRaw').textContent = `${latestSamples[latestSamples.length - 1]}`;
  el('stRawMean').textContent = `${rs.mean.toFixed(3)} V`;
  el('stRawPk').textContent = `${(rs.pk * 1000).toFixed(1)} mV`;

  el('stFiltV').textContent = `${fsStats.last.toFixed(3)} V`;
  el('stFiltPk').textContent = `${(fsStats.pk * 1000).toFixed(1)} mV`;
  const ratio = fsStats.pk > 1e-6 ? (rs.pk / fsStats.pk) : 1.0;
  el('stNoiseRed').textContent = `${ratio.toFixed(1)}x`;
  el('stNote').textContent = note;
  el('coeffBox').textContent = cText;

  drawVoltagePlot(el('rawTimeCanvas'), rawV, null, vref, fs, 200);
  drawFftPlot(el('rawFftCanvas'), computeFFT(rawV), fs, '#38bdf8', 200);
  drawVoltagePlot(el('filtTimeCanvas'), rawV, filt, vref, fs, 210);
  drawFftPlot(el('filtFftCanvas'), computeFFT(filt), fs, '#34d399', 210);
}

async function pollLoop() {
  try {
    if (!el('pauseCheck').checked) {
      const res = await fetch('/api/data');
      const d = await res.json();
      el('statusPill').textContent = d.status;
      el('rxRate').textContent = `${d.rx_hz} samples/s`;
      if (d.samples.length > 0) latestSamples = d.samples;
      render();
    }
  } catch (_) {}
  setTimeout(pollLoop, 80);
}

refreshPorts();
syncParamUI();
pollLoop();
</script>
</body>
</html>
"""


# ---------------------------------------------------------------------------
# HTTP Server
# ---------------------------------------------------------------------------

class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass  # Keep terminal clean

    def _send_json(self, obj, code=200):
        body = json.dumps(obj).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        parsed = urllib.parse.urlparse(self.path)
        qs = urllib.parse.parse_qs(parsed.query)

        if parsed.path == "/":
            body = HTML_PAGE.encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        elif parsed.path == "/api/ports":
            self._send_json({"ports": list_serial_ports()})
        elif parsed.path == "/api/data":
            self._send_json(HUB.snapshot(512))
        elif parsed.path == "/api/connect":
            port = qs.get("port", [""])[0]
            baud = int(qs.get("baud", ["115200"])[0])
            ok = HUB.start_uart(port, baud)
            self._send_json({"ok": ok})
        elif parsed.path == "/api/demo":
            fs = float(qs.get("fs", ["1000"])[0])
            HUB.start_demo(fs)
            self._send_json({"ok": True})
        elif parsed.path == "/api/stop":
            HUB.stop()
            self._send_json({"ok": True})
        else:
            self.send_error(404)

    def do_POST(self):
        parsed = urllib.parse.urlparse(self.path)
        if parsed.path == "/api/paste":
            length = int(self.headers.get("Content-Length", "0"))
            raw_text = self.rfile.read(length).decode("utf-8", errors="ignore")
            vals = []
            for tok in raw_text.replace(",", " ").replace(";", " ").split():
                try:
                    vals.append(int(float(tok)))
                except ValueError:
                    pass
            if vals:
                HUB.push_pasted(vals)
            self._send_json({"loaded": len(vals)})
        else:
            self.send_error(404)


class ReusableTCPServer(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True
    allow_reuse_address = True


def main():
    port = 8765
    server = None
    for candidate in range(8765, 8775):
        try:
            server = ReusableTCPServer(("127.0.0.1", candidate), Handler)
            port = candidate
            break
        except OSError:
            continue

    if server is None:
        raise RuntimeError("Could not bind a local port in 8765..8774")

    url = f"http://127.0.0.1:{port}/"
    print(f"UART Live DSP Voltage Studio running at: {url}")
    print("Press Ctrl+C to stop.")
    threading.Timer(0.4, lambda: webbrowser.open(url)).start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nShutting down...")
        HUB.stop()
        server.shutdown()


if __name__ == "__main__":
    main()
