#ifndef MEDIAN_FILTER_H
#define MEDIAN_FILTER_H

#include <stdbool.h>
#include <stdint.h>

/**
 * @file median_filter.h
 * @brief 3-point sliding-window median filter for spike / EMI impulse rejection.
 *
 * Computes the median of the most recent 3 samples {x[n-2], x[n-1], x[n]} in O(1)
 * time with zero multiplications or divisions. On the first sample after init,
 * the delay line is primed with x[0] so startup avoids zero-bias and single-sample
 * boundary glitches.
 */

typedef struct
{
    uint16_t x1;          /**< Previous sample x[n-1] */
    uint16_t x2;          /**< Sample before previous x[n-2] */
    uint16_t output;      /**< Most recent median output */
    bool     initialized; /**< True after the first sample primes the window */
} median3_t;

typedef struct
{
    int16_t x1;           /**< Previous Q15 sample x[n-1] */
    int16_t x2;           /**< Q15 sample before previous x[n-2] */
    int16_t output;       /**< Most recent median output */
    bool    initialized;  /**< True after the first sample primes the window */
} median3_q15_t;

/**
 * @brief Initialize (or reset) a 3-point unsigned 16-bit median filter.
 *
 * @param filter Pointer to filter instance.
 */
void median3_init(median3_t *filter);

/**
 * @brief Push one raw sample (e.g. 12-bit ADC) and return the 3-point median.
 *
 * @param filter     Pointer to filter instance.
 * @param raw_sample New input sample.
 * @return Filtered median value (0 if filter is NULL).
 */
uint16_t median3_update(median3_t *filter, uint16_t raw_sample);

/**
 * @brief Return the most recent 3-point median output without advancing state.
 *
 * @param filter Pointer to filter instance.
 * @return Last computed median value (0 if filter is NULL or uninitialized).
 */
uint16_t median3_get(const median3_t *filter);

/**
 * @brief Process a block of unsigned 16-bit samples (in-place safe when out == in).
 *
 * @param filter Pointer to filter instance.
 * @param in     Input sample array.
 * @param out    Output sample array.
 * @param len    Number of samples to process.
 */
void median3_process_block(median3_t *filter,
                           const uint16_t *in,
                           uint16_t *out,
                           uint32_t len);

/**
 * @brief Initialize (or reset) a 3-point signed Q15 median filter.
 *
 * @param filter Pointer to filter instance.
 */
void median3_q15_init(median3_q15_t *filter);

/**
 * @brief Push one signed Q15 sample and return the 3-point median.
 *
 * @param filter     Pointer to filter instance.
 * @param sample_q15 New Q15 input sample.
 * @return Filtered median value (0 if filter is NULL).
 */
int16_t median3_q15_update(median3_q15_t *filter, int16_t sample_q15);

/**
 * @brief Return the most recent Q15 3-point median output without advancing state.
 *
 * @param filter Pointer to filter instance.
 * @return Last computed median value (0 if filter is NULL or uninitialized).
 */
int16_t median3_q15_get(const median3_q15_t *filter);

/**
 * @brief Process a block of signed Q15 samples (in-place safe when out == in).
 *
 * @param filter Pointer to filter instance.
 * @param in     Input Q15 sample array.
 * @param out    Output Q15 sample array.
 * @param len    Number of samples to process.
 */
void median3_q15_process_block(median3_q15_t *filter,
                               const int16_t *in,
                               int16_t *out,
                               uint32_t len);

#endif
