#include "fir_filter.h"
#include "dsp_q15.h"
#include <stddef.h>

bool fir_q15_init(fir_q15_t *filter,
                  const int16_t *coeffs,
                  int16_t *state,
                  uint16_t num_taps)
{
    if ((filter == NULL) || (coeffs == NULL) || (state == NULL) || (num_taps == 0U))
    {
        return false;
    }

    filter->coeffs   = coeffs;
    filter->state    = state;
    filter->num_taps = num_taps;
    filter->head     = 0U;

    fir_q15_reset(filter);
    return true;
}

void fir_q15_reset(fir_q15_t *filter)
{
    if ((filter == NULL) || (filter->state == NULL))
    {
        return;
    }

    for (uint16_t i = 0U; i < filter->num_taps; i++)
    {
        filter->state[i] = 0;
    }
    filter->head = 0U;
}

int16_t fir_q15_process_sample(fir_q15_t *filter, int16_t input)
{
    if ((filter == NULL) || (filter->coeffs == NULL) ||
        (filter->state == NULL) || (filter->num_taps == 0U))
    {
        return 0;
    }

    const uint16_t num_taps = filter->num_taps;
    const uint16_t head     = filter->head;
    const int16_t *coeffs   = filter->coeffs;
    int16_t       *state    = filter->state;

    state[head] = input;

    int64_t acc = 0;

    /* Convolve newest samples: state[head] down to state[0] */
    for (uint16_t i = 0U; i <= head; i++)
    {
        acc += (int32_t)(*coeffs++) * (int32_t)state[head - i];
    }

    /* Convolve wrapped older samples: state[num_taps - 1] down to state[head + 1] */
    const uint16_t tail_count = (uint16_t)(num_taps - 1U - head);
    const uint16_t last_idx   = (uint16_t)(num_taps - 1U);
    for (uint16_t i = 0U; i < tail_count; i++)
    {
        acc += (int32_t)(*coeffs++) * (int32_t)state[last_idx - i];
    }

    filter->head = ((uint16_t)(head + 1U) < num_taps) ? (uint16_t)(head + 1U) : 0U;

    return dsp_q30_to_q15_sat(acc);
}

void fir_q15_process_block(fir_q15_t *filter,
                           const int16_t *in,
                           int16_t *out,
                           uint32_t len)
{
    if ((filter == NULL) || (in == NULL) || (out == NULL))
    {
        return;
    }

    for (uint32_t i = 0U; i < len; i++)
    {
        out[i] = fir_q15_process_sample(filter, in[i]);
    }
}
