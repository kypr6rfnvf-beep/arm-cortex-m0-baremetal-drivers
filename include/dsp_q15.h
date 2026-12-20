#ifndef DSP_Q15_H
#define DSP_Q15_H

#include <stdint.h>

/**
 * @file dsp_q15.h
 * @brief Fixed-point Q15 / Q30 saturation and 12-bit ADC conversion helpers.
 *
 * Q15 represents signed values in [-1.0, +1.0 - 2^-15] as [-32768, 32767].
 * Q30 represents signed values in [-2.0, +2.0 - 2^-30] in int32_t.
 */

#define DSP_Q15_MIN ((int32_t)(-32768))
#define DSP_Q15_MAX ((int32_t)(32767))

#define DSP_ADC12_MAX ((int32_t)4095)
#define DSP_ADC12_MID ((int32_t)2048)

/**
 * @brief Saturate a signed 32-bit value to Q15 (int16_t) range [-32768, 32767].
 */
static inline int16_t dsp_sat_q15(int32_t x)
{
    if (x > DSP_Q15_MAX)
    {
        return (int16_t)DSP_Q15_MAX;
    }
    if (x < DSP_Q15_MIN)
    {
        return (int16_t)DSP_Q15_MIN;
    }
    return (int16_t)x;
}

/**
 * @brief Saturate a signed 64-bit value to signed 32-bit range.
 */
static inline int32_t dsp_sat_q31(int64_t x)
{
    if (x > (int64_t)INT32_MAX)
    {
        return INT32_MAX;
    }
    if (x < (int64_t)INT32_MIN)
    {
        return INT32_MIN;
    }
    return (int32_t)x;
}

/**
 * @brief Round and shift a Q30 accumulator (int64_t) to saturated Q15.
 */
static inline int16_t dsp_q30_to_q15_sat(int64_t acc_q30)
{
    int64_t rounded = (acc_q30 + ((int64_t)1 << 14)) >> 15;
    if (rounded > (int64_t)DSP_Q15_MAX)
    {
        return (int16_t)DSP_Q15_MAX;
    }
    if (rounded < (int64_t)DSP_Q15_MIN)
    {
        return (int16_t)DSP_Q15_MIN;
    }
    return (int16_t)rounded;
}

/**
 * @brief Convert unsigned 12-bit ADC reading [0..4095] to unipolar Q15 [0..32760].
 *
 * Preserves DC level for unipolar sensor signals (e.g. potentiometers, DC+ripple).
 */
static inline int16_t dsp_adc12_to_q15_unipolar(uint16_t raw)
{
    uint16_t masked = raw & 0x0FFFU;
    return (int16_t)(masked << 3);
}

/**
 * @brief Convert unipolar Q15 sample back to clamped 12-bit ADC range [0..4095].
 */
static inline uint16_t dsp_q15_to_adc12_unipolar(int16_t q15)
{
    int32_t val = ((int32_t)q15 + 4) >> 3;
    if (val < 0)
    {
        return 0U;
    }
    if (val > DSP_ADC12_MAX)
    {
        return (uint16_t)DSP_ADC12_MAX;
    }
    return (uint16_t)val;
}

/**
 * @brief Convert unsigned 12-bit ADC reading [0..4095] to bipolar Q15 [-32768..32752].
 *
 * Centers mid-scale (2048) at 0 for AC signals.
 */
static inline int16_t dsp_adc12_to_q15_bipolar(uint16_t raw)
{
    int32_t centered = (int32_t)(raw & 0x0FFFU) - DSP_ADC12_MID;
    return (int16_t)(centered << 4);
}

/**
 * @brief Convert bipolar Q15 sample back to clamped 12-bit ADC range [0..4095].
 */
static inline uint16_t dsp_q15_to_adc12_bipolar(int16_t q15)
{
    int32_t val = (((int32_t)q15 + 8) >> 4) + DSP_ADC12_MID;
    if (val < 0)
    {
        return 0U;
    }
    if (val > DSP_ADC12_MAX)
    {
        return (uint16_t)DSP_ADC12_MAX;
    }
    return (uint16_t)val;
}

#endif
