#ifndef IIR_FILTER_H
#define IIR_FILTER_H

#include <stdbool.h>
#include <stdint.h>

/**
 * @file iir_filter.h
 * @brief Fixed-point Direct Form I cascaded Biquad IIR filter.
 *
 * Difference equation per stage:
 *   y[n] = b0*x[n] + b1*x[n-1] + b2*x[n-2] - a1*y[n-1] - a2*y[n-2]
 *
 * Coefficients use Q29 signed representation (scale = 2^29 = 536870912),
 * allowing coefficients in [-4.0, +4.0) without post-shifting (since |a1| < 2).
 * Internal states x[n-1], x[n-2], y[n-1], y[n-2] are maintained in Q30
 * to eliminate quantization limit cycles and preserve precision across cascades.
 */

typedef struct
{
    int32_t b0; /**< Feedforward coefficient b0 in Q29 */
    int32_t b1; /**< Feedforward coefficient b1 in Q29 */
    int32_t b2; /**< Feedforward coefficient b2 in Q29 */
    int32_t a1; /**< Feedback coefficient a1 in Q29 (with standard +a1*z^-1 denominator) */
    int32_t a2; /**< Feedback coefficient a2 in Q29 (with standard +a2*z^-2 denominator) */
} iir_biquad_coeffs_t;

typedef struct
{
    int32_t x1; /**< Delayed input x[n-1] in Q30 */
    int32_t x2; /**< Delayed input x[n-2] in Q30 */
    int32_t y1; /**< Delayed output y[n-1] in Q30 */
    int32_t y2; /**< Delayed output y[n-2] in Q30 */
} iir_biquad_state_t;

typedef struct
{
    const iir_biquad_coeffs_t *coeffs;     /**< Array of num_stages coefficient structs */
    iir_biquad_state_t        *states;     /**< Caller-owned state array of length num_stages */
    uint8_t                    num_stages; /**< Number of cascaded second-order sections (> 0) */
} iir_biquad_q15_t;

/**
 * @brief Initialize a cascaded Q15 Biquad IIR filter and clear all states.
 *
 * @param filter     Pointer to filter instance.
 * @param coeffs     Array of biquad coefficient sets (length num_stages).
 * @param states     Caller-allocated state array (length num_stages).
 * @param num_stages Number of cascaded biquad sections (must be > 0).
 * @return true on success, false if any argument is invalid.
 */
bool iir_biquad_q15_init(iir_biquad_q15_t *filter,
                         const iir_biquad_coeffs_t *coeffs,
                         iir_biquad_state_t *states,
                         uint8_t num_stages);

/**
 * @brief Zero all delay elements (x1, x2, y1, y2) across every biquad stage.
 */
void iir_biquad_q15_reset(iir_biquad_q15_t *filter);

/**
 * @brief Process one Q15 sample through all cascaded biquad stages.
 */
int16_t iir_biquad_q15_process_sample(iir_biquad_q15_t *filter, int16_t input);

/**
 * @brief Process a block of Q15 samples (in-place safe when out == in).
 */
void iir_biquad_q15_process_block(iir_biquad_q15_t *filter,
                                  const int16_t *in,
                                  int16_t *out,
                                  uint32_t len);

#endif
