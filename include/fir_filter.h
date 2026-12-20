#ifndef FIR_FILTER_H
#define FIR_FILTER_H

#include <stdbool.h>
#include <stdint.h>

/**
 * @file fir_filter.h
 * @brief Fixed-point Q15 FIR filter with O(1) circular delay line.
 */

typedef struct
{
    const int16_t *coeffs;   /**< Tap coefficients h[0..num_taps-1] in Q15 */
    int16_t       *state;    /**< Caller-owned circular buffer of length num_taps */
    uint16_t       num_taps; /**< Number of filter taps (> 0) */
    uint16_t       head;     /**< Index where the newest sample is written */
} fir_q15_t;

/**
 * @brief Initialize a Q15 FIR filter instance and zero its delay buffer.
 *
 * @param filter   Pointer to filter state struct.
 * @param coeffs   Pointer to Q15 coefficient array of length num_taps.
 * @param state    Pointer to caller-allocated scratch buffer of length num_taps.
 * @param num_taps Number of filter taps (must be > 0).
 * @return true on success, false if any argument is invalid.
 */
bool fir_q15_init(fir_q15_t *filter,
                  const int16_t *coeffs,
                  int16_t *state,
                  uint16_t num_taps);

/**
 * @brief Clear the FIR filter delay buffer to zero.
 */
void fir_q15_reset(fir_q15_t *filter);

/**
 * @brief Process a single Q15 input sample and return the filtered Q15 output.
 */
int16_t fir_q15_process_sample(fir_q15_t *filter, int16_t input);

/**
 * @brief Process a block of Q15 samples (in-place safe when out == in).
 */
void fir_q15_process_block(fir_q15_t *filter,
                           const int16_t *in,
                           int16_t *out,
                           uint32_t len);

#endif
