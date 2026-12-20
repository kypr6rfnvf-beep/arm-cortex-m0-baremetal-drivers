#ifndef FILTER_COEFFS_H
#define FILTER_COEFFS_H

#include "iir_filter.h"
#include <stdint.h>

/**
 * @file filter_coeffs.h
 * @brief Precomputed fixed-point filter coefficients for fs = 1000 Hz, fc = 100 Hz.
 */

/*
 * 31-tap Hamming-windowed sinc low-pass FIR filter (Q15)
 *   Sample rate (fs): 1000 Hz
 *   Cutoff (-6 dB):   100 Hz
 *   Passband ripple:  < 0.1 dB up to 50 Hz
 *   Stopband atten.:  > 40 dB @ 150 Hz, > 84 dB @ 250 Hz
 *   Sum of taps:      32768 (exact unity DC gain)
 */
#define FIR_LPF_100HZ_FS1000_TAPS 31U

static const int16_t fir_lpf_100hz_fs1000_coeffs[FIR_LPF_100HZ_FS1000_TAPS] = {
    0,     39,    91,   139,   129,    0,  -271,  -609,
    -832, -696,    0,  1297,  3011, 4755,  6059,  6544,
    6059, 4755, 3011,  1297,     0, -696,  -832,  -609,
    -271,    0,  129,   139,    91,   39,     0
};

/*
 * 2nd-order Butterworth low-pass Biquad IIR filter (Q29)
 *   Sample rate (fs): 1000 Hz
 *   Cutoff (-3 dB):   100 Hz
 *   Roll-off:         -40 dB/decade
 *   H(z) = (b0 + b1*z^-1 + b2*z^-2) / (1 + a1*z^-1 + a2*z^-2)
 */
#define IIR_BUTTER2_100HZ_FS1000_STAGES 1U

static const iir_biquad_coeffs_t iir_butter2_lpf_100hz_fs1000[IIR_BUTTER2_100HZ_FS1000_STAGES] = {
    {
        .b0 = 36214774,
        .b1 = 72429549,
        .b2 = 36214774,
        .a1 = -613632985,
        .a2 = 221621170
    }
};

/*
 * 4th-order Butterworth low-pass IIR filter (2 cascaded Biquad stages, Q29)
 *   Sample rate (fs): 1000 Hz
 *   Cutoff (-3 dB):   100 Hz
 *   Roll-off:         -80 dB/decade
 */
#define IIR_BUTTER4_100HZ_FS1000_STAGES 2U

static const iir_biquad_coeffs_t iir_butter4_lpf_100hz_fs1000[IIR_BUTTER4_100HZ_FS1000_STAGES] = {
    {
        .b0 = 41852492,
        .b1 = 83704983,
        .b2 = 41852492,
        .a1 = -709159998,
        .a2 = 339699053
    },
    {
        .b0 = 33224361,
        .b1 = 66448722,
        .b2 = 33224361,
        .a1 = -562962611,
        .a2 = 158989144
    }
};

#endif
