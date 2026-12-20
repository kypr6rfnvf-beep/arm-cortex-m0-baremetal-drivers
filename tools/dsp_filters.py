"""
DSP Filter Simulator & Fixed-Point (Q15 / Q29 / Q30) Coefficient Generator.

Zero external dependencies (uses Python standard library only).
Designed to match fixed-point C implementations (Q15 samples, Q15 FIR taps,
Q29 biquad coefficients with Q30 internal state, and Q30 EMA state).
"""

import math
import random


# ---------------------------------------------------------------------------
# 1. Fixed-Point Helpers (matches dsp_q15.h conventions)
# ---------------------------------------------------------------------------

Q15_MIN = -32768
Q15_MAX = 32767
Q31_MIN = -(1 << 31)
Q31_MAX = (1 << 31) - 1


def sat_q15(x: int) -> int:
    """Saturate an integer to signed 16-bit Q15 range [-32768, 32767]."""
    return max(Q15_MIN, min(Q15_MAX, x))


def sat_q31(x: int) -> int:
    """Saturate an integer to signed 32-bit range."""
    return max(Q31_MIN, min(Q31_MAX, x))


def float_to_q(x: float, frac_bits: int = 15, total_bits: int = 16) -> int:
    """Convert float to signed fixed-point integer with round-to-nearest and saturation."""
    scale = float(1 << frac_bits)
    scaled = x * scale
    rounded = int(scaled + 0.5) if scaled >= 0.0 else int(scaled - 0.5)
    min_val = -(1 << (total_bits - 1))
    max_val = (1 << (total_bits - 1)) - 1
    return max(min_val, min(max_val, rounded))


def q_to_float(q: int, frac_bits: int = 15) -> float:
    """Convert signed fixed-point integer back to float."""
    return float(q) / float(1 << frac_bits)


def q30_to_q15_sat(acc_q30: int) -> int:
    """Round-half-up shift Q30 accumulator to saturated Q15."""
    rounded = (acc_q30 + (1 << 14)) >> 15
    return sat_q15(rounded)


def adc12_to_q15_unipolar(raw: int) -> int:
    """Map 12-bit unsigned ADC [0..4095] -> unipolar Q15 [0..32760]."""
    return (raw & 0x0FFF) << 3


def q15_to_adc12_unipolar(q15: int) -> int:
    """Map unipolar Q15 back to clamped 12-bit ADC [0..4095]."""
    val = (q15 + 4) >> 3
    return max(0, min(4095, val))


# ---------------------------------------------------------------------------
# 2. Filter Design & Coefficient Generators
# ---------------------------------------------------------------------------

def design_ema_alpha(fc: float, fs: float) -> tuple[float, int]:
    """Return (alpha_float, alpha_q15) for a 1st-order EMA with -3 dB cutoff fc."""
    # Exact impulse-invariant pole: alpha = 1 - exp(-2*pi*fc/fs)
    alpha = 1.0 - math.exp(-2.0 * math.pi * fc / fs)
    return alpha, float_to_q(alpha, frac_bits=15, total_bits=16)


def design_fir_lowpass(fc: float, fs: float, num_taps: int = 31) -> tuple[list[float], list[int]]:
    """
    Design a linear-phase Hamming-windowed sinc low-pass FIR filter.
    Returns (taps_float, taps_q15) normalized to exact unity DC gain.
    """
    if num_taps < 1 or num_taps % 2 == 0:
        raise ValueError("num_taps must be a positive odd integer for symmetric Type-I FIR")

    m_mid = (num_taps - 1) / 2.0
    fc_norm = fc / fs
    taps = []
    for i in range(num_taps):
        m = i - m_mid
        sinc = 2.0 * fc_norm if m == 0.0 else math.sin(2.0 * math.pi * fc_norm * m) / (math.pi * m)
        hamming = 0.54 - 0.46 * math.cos(2.0 * math.pi * i / (num_taps - 1))
        taps.append(sinc * hamming)

    total = sum(taps)
    taps = [h / total for h in taps]

    # Quantize to Q15 and adjust center tap so sum == 32768 (unity DC gain)
    taps_q15 = [float_to_q(h, frac_bits=15, total_bits=16) for h in taps]
    diff = (1 << 15) - sum(taps_q15)
    taps_q15[num_taps // 2] = sat_q15(taps_q15[num_taps // 2] + diff)
    return taps, taps_q15


def design_butterworth_2nd(fc: float, fs: float) -> tuple[dict[str, float], dict[str, int]]:
    """
    Design a 2nd-order Butterworth low-pass biquad via bilinear transform.
    Returns (coeffs_float, coeffs_q29) for:
      y[n] = b0*x[n] + b1*x[n-1] + b2*x[n-2] - a1*y[n-1] - a2*y[n-2]
    """
    if not (0.0 < fc < fs / 2.0):
        raise ValueError("fc must satisfy 0 < fc < fs/2")

    k = math.tan(math.pi * fc / fs)
    norm = 1.0 / (1.0 + math.sqrt(2.0) * k + k * k)
    b0 = k * k * norm
    b1 = 2.0 * b0
    b2 = b0
    a1 = 2.0 * (k * k - 1.0) * norm
    a2 = (1.0 - math.sqrt(2.0) * k + k * k) * norm

    cf = {"b0": b0, "b1": b1, "b2": b2, "a1": a1, "a2": a2}
    cq29 = {name: float_to_q(val, frac_bits=29, total_bits=32) for name, val in cf.items()}
    return cf, cq29


def design_notch(f0: float, fs: float, q_factor: float = 10.0) -> tuple[dict[str, float], dict[str, int]]:
    """
    Design a 2nd-order IIR Notch (band-stop) biquad filter.
    Returns (coeffs_float, coeffs_q29).
    """
    if not (0.0 < f0 < fs / 2.0):
        raise ValueError("f0 must satisfy 0 < f0 < fs/2")

    w0 = 2.0 * math.pi * f0 / fs
    alpha = math.sin(w0) / (2.0 * q_factor)
    a0 = 1.0 + alpha
    b0 = 1.0 / a0
    b1 = (-2.0 * math.cos(w0)) / a0
    b2 = 1.0 / a0
    a1 = b1
    a2 = (1.0 - alpha) / a0

    cf = {"b0": b0, "b1": b1, "b2": b2, "a1": a1, "a2": a2}
    cq29 = {name: float_to_q(val, frac_bits=29, total_bits=32) for name, val in cf.items()}
    return cf, cq29


# ---------------------------------------------------------------------------
# 3. Filter Implementations (Float & Fixed-Point Side-by-Side)
# ---------------------------------------------------------------------------

class EMAFilterFloat:
    def __init__(self, alpha: float, initial: float = 0.0):
        self.alpha = alpha
        self.y = initial

    def step(self, x: float) -> float:
        self.y += self.alpha * (x - self.y)
        return self.y


class EMAFilterQ15:
    """Q15 EMA filter keeping internal state in Q30 to eliminate deadband."""
    def __init__(self, alpha_q15: int, initial_q15: int = 0):
        self.alpha_q15 = alpha_q15
        self.state_q30 = initial_q15 << 15

    def step(self, x_q15: int) -> int:
        err_q30 = (x_q15 << 15) - self.state_q30
        delta_q30 = (self.alpha_q15 * err_q30 + (1 << 14)) >> 15
        self.state_q30 = sat_q31(self.state_q30 + delta_q30)
        return q30_to_q15_sat(self.state_q30)


class MovingAvgFloat:
    def __init__(self, window_size: int):
        self.n = window_size
        self.buf = [0.0] * window_size
        self.head = 0
        self.count = 0
        self.running_sum = 0.0

    def step(self, x: float) -> float:
        if self.count < self.n:
            self.count += 1
        else:
            self.running_sum -= self.buf[self.head]
        self.buf[self.head] = x
        self.running_sum += x
        self.head = (self.head + 1) % self.n
        return self.running_sum / self.count


class MovingAvgQ15:
    """O(1) Moving Average filter using a circular buffer and 32-bit running sum."""
    def __init__(self, window_size: int):
        self.n = window_size
        self.buf = [0] * window_size
        self.head = 0
        self.count = 0
        self.running_sum = 0

    def step(self, x_q15: int) -> int:
        if self.count < self.n:
            self.count += 1
        else:
            self.running_sum -= self.buf[self.head]
        self.buf[self.head] = x_q15
        self.running_sum += x_q15
        self.head = (self.head + 1) % self.n
        # Round-to-nearest integer division
        denom = self.count
        if self.running_sum >= 0:
            avg = (self.running_sum + denom // 2) // denom
        else:
            avg = -((-self.running_sum + denom // 2) // denom)
        return sat_q15(avg)


class MedianFilter:
    """Sliding-window Median filter (works identically for float or Q15 int)."""
    def __init__(self, window_size: int = 3):
        if window_size < 1 or window_size % 2 == 0:
            raise ValueError("window_size must be a positive odd integer")
        self.n = window_size
        self.buf = [0] * window_size
        self.head = 0
        self.count = 0

    def step(self, x):
        self.buf[self.head] = x
        self.head = (self.head + 1) % self.n
        if self.count < self.n:
            self.count += 1
        window = sorted(self.buf[:self.count])
        return window[self.count // 2]


class BiquadFloat:
    def __init__(self, coeffs: dict[str, float]):
        self.c = coeffs
        self.x1 = self.x2 = self.y1 = self.y2 = 0.0

    def step(self, x0: float) -> float:
        c = self.c
        y0 = (c["b0"] * x0 + c["b1"] * self.x1 + c["b2"] * self.x2
              - c["a1"] * self.y1 - c["a2"] * self.y2)
        self.x2, self.x1 = self.x1, x0
        self.y2, self.y1 = self.y1, y0
        return y0


class BiquadQ29:
    """
    Matches drivers/iir_filter.c bit-for-bit:
      - Q15 input promoted to Q30 (<< 15)
      - Q29 coefficients (range [-4.0, +4.0))
      - Q29 * Q30 = Q59 accumulator -> round & shift >> 29 back to Q30 state
      - Output rounded >> 15 back to Q15
    """
    def __init__(self, coeffs_q29: dict[str, int]):
        self.c = coeffs_q29
        self.x1 = self.x2 = self.y1 = self.y2 = 0

    def step(self, x_q15: int) -> int:
        c = self.c
        x0 = x_q15 << 15
        acc = (c["b0"] * x0 + c["b1"] * self.x1 + c["b2"] * self.x2
               - c["a1"] * self.y1 - c["a2"] * self.y2)
        y0 = sat_q31((acc + (1 << 28)) >> 29)
        self.x2, self.x1 = self.x1, x0
        self.y2, self.y1 = self.y1, y0
        return sat_q15((y0 + (1 << 14)) >> 15)


class FIRFloat:
    def __init__(self, taps: list[float]):
        self.taps = taps
        self.state = [0.0] * len(taps)
        self.head = 0

    def step(self, x: float) -> float:
        n = len(self.taps)
        self.state[self.head] = x
        acc = 0.0
        for i in range(n):
            idx = (self.head - i) % n
            acc += self.taps[i] * self.state[idx]
        self.head = (self.head + 1) % n
        return acc


class FIRQ15:
    """Matches drivers/fir_filter.c bit-for-bit (Q15 taps * Q15 state -> Q30 -> Q15)."""
    def __init__(self, taps_q15: list[int]):
        self.taps = taps_q15
        self.state = [0] * len(taps_q15)
        self.head = 0

    def step(self, x_q15: int) -> int:
        n = len(self.taps)
        self.state[self.head] = x_q15
        acc = 0
        for i in range(n):
            idx = (self.head - i) % n
            acc += self.taps[i] * self.state[idx]
        self.head = (self.head + 1) % n
        return q30_to_q15_sat(acc)


# ---------------------------------------------------------------------------
# 4. C Header Generator & Verification Suite
# ---------------------------------------------------------------------------

def format_biquad_c(name: str, cq29: dict[str, int]) -> str:
    return (
        f"static const iir_biquad_coeffs_t {name}[1] = {{\n"
        f"    {{\n"
        f"        .b0 = {cq29['b0']},\n"
        f"        .b1 = {cq29['b1']},\n"
        f"        .b2 = {cq29['b2']},\n"
        f"        .a1 = {cq29['a1']},\n"
        f"        .a2 = {cq29['a2']}\n"
        f"    }}\n"
        f"}};"
    )


def rms(values: list[float]) -> float:
    return math.sqrt(sum(v * v for v in values) / len(values))


def run_verification() -> None:
    rng = random.Random(42)

    # 1. Test 1st-Order EMA (fs = 100 Hz, fc = 2 Hz)
    alpha_f, alpha_q15 = design_ema_alpha(fc=2.0, fs=100.0)
    ema_f = EMAFilterFloat(alpha_f, initial=0.5)
    ema_q = EMAFilterQ15(alpha_q15, initial_q15=float_to_q(0.5))
    errs = []
    for i in range(300):
        x = 0.5 + 0.1 * math.sin(2.0 * math.pi * 0.5 * (i / 100.0)) + rng.gauss(0.0, 0.05)
        xq = float_to_q(x)
        yf = ema_f.step(x)
        yq = q_to_float(ema_q.step(xq))
        errs.append(yf - yq)
    print(f"[EMA]        alpha={alpha_f:.5f} (Q15={alpha_q15}) | Float vs Q15 RMS diff = {rms(errs):.6f}")

    # 2. Test Moving Average (N = 20 samples -> nulls 50 Hz at fs = 1000 Hz)
    ma_f = MovingAvgFloat(20)
    ma_q = MovingAvgQ15(20)
    errs = []
    hum_out = []
    for i in range(200):
        x = 0.4 + 0.3 * math.sin(2.0 * math.pi * 50.0 * (i / 1000.0))
        xq = float_to_q(x)
        yf = ma_f.step(x)
        yq = q_to_float(ma_q.step(xq))
        errs.append(yf - yq)
        if i >= 40:
            hum_out.append(yq - 0.4)
    print(f"[MovingAvg]  N=20 @ 1kHz (50Hz null) | Residual hum RMS = {rms(hum_out):.6f} | Float vs Q15 RMS diff = {rms(errs):.6f}")

    # 3. Test 3-pt Median Filter on EMI spikes
    med = MedianFilter(3)
    seq = [100, 102, 4095, 101, 103, -4000, 102]
    med_out = [med.step(v) for v in seq]
    assert med_out == [100, 102, 102, 102, 103, 101, 102], f"Unexpected median output: {med_out}"
    print(f"[Median-3]   Input={seq} -> Output={med_out} (spikes eliminated)")

    # 4. Test 2nd-Order Butterworth (fs = 1000 Hz, fc = 100 Hz)
    bw_f_c, bw_q29_c = design_butterworth_2nd(fc=100.0, fs=1000.0)
    bw_f = BiquadFloat(bw_f_c)
    bw_q = BiquadQ29(bw_q29_c)
    errs = []
    hf_in, hf_out = [], []
    for i in range(400):
        t = i / 1000.0
        sig = 0.3 * math.sin(2.0 * math.pi * 10.0 * t)
        hf = 0.4 * math.sin(2.0 * math.pi * 300.0 * t)
        x = sig + hf
        xq = float_to_q(x)
        yf = bw_f.step(x)
        yq = q_to_float(bw_q.step(xq))
        errs.append(yf - yq)
        if i >= 100:
            hf_in.append(x - sig)
            hf_out.append(yq - 0.3 * math.sin(2.0 * math.pi * 10.0 * t - 0.14))  # check attenuation
    print(f"[Butter2]    fc=100Hz fs=1kHz | Float vs Q29/Q30 RMS diff = {rms(errs):.6f}")

    # 5. Test 50 Hz Notch (fs = 1000 Hz, Q = 10)
    n_f_c, n_q29_c = design_notch(f0=50.0, fs=1000.0, q_factor=10.0)
    n_f = BiquadFloat(n_f_c)
    n_q = BiquadQ29(n_q29_c)
    errs = []
    notch_steady = []
    for i in range(500):
        t = i / 1000.0
        x = 0.5 * math.sin(2.0 * math.pi * 50.0 * t)
        xq = float_to_q(x)
        yf = n_f.step(x)
        yq = q_to_float(n_q.step(xq))
        errs.append(yf - yq)
        if i >= 300:
            notch_steady.append(yq)
    print(f"[Notch 50Hz] Q=10 fs=1kHz | 50Hz steady RMS = {rms(notch_steady):.5f} (from 0.354) | Float vs Q29 RMS diff = {rms(errs):.6f}")

    # 6. Test 31-tap FIR (fs = 1000 Hz, fc = 100 Hz)
    fir_taps_f, fir_taps_q = design_fir_lowpass(fc=100.0, fs=1000.0, num_taps=31)
    fir_f = FIRFloat(fir_taps_f)
    fir_q = FIRQ15(fir_taps_q)
    errs = []
    for i in range(300):
        t = i / 1000.0
        x = 0.4 * math.sin(2.0 * math.pi * 20.0 * t) + 0.3 * math.sin(2.0 * math.pi * 250.0 * t)
        xq = float_to_q(x)
        yf = fir_f.step(x)
        yq = q_to_float(fir_q.step(xq))
        errs.append(yf - yq)
    print(f"[FIR-31]     fc=100Hz fs=1kHz | Tap sum Q15={sum(fir_taps_q)} | Float vs Q15 RMS diff = {rms(errs):.6f}")

    print("\n--- Ready-to-copy Q29 C Coefficients (50 Hz & 60 Hz Notch @ fs=1000 Hz, Q=10) ---")
    print(format_biquad_c("iir_notch_50hz_fs1000", n_q29_c))
    _, n60_q29 = design_notch(f0=60.0, fs=1000.0, q_factor=10.0)
    print(format_biquad_c("iir_notch_60hz_fs1000", n60_q29))


if __name__ == "__main__":
    run_verification()
