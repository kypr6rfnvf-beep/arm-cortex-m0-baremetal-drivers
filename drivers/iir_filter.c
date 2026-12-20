#include "iir_filter.h"
#include "dsp_q15.h"
#include <stddef.h>

bool iir_biquad_q15_init(iir_biquad_q15_t *filter,
                         const iir_biquad_coeffs_t *coeffs,
                         iir_biquad_state_t *states,
                         uint8_t num_stages)
{
    if ((filter == NULL) || (coeffs == NULL) || (states == NULL) || (num_stages == 0U))
    {
        return false;
    }

    filter->coeffs     = coeffs;
    filter->states     = states;
    filter->num_stages = num_stages;

    iir_biquad_q15_reset(filter);
    return true;
}

void iir_biquad_q15_reset(iir_biquad_q15_t *filter)
{
    if ((filter == NULL) || (filter->states == NULL))
    {
        return;
    }

    for (uint8_t s = 0U; s < filter->num_stages; s++)
    {
        filter->states[s].x1 = 0;
        filter->states[s].x2 = 0;
        filter->states[s].y1 = 0;
        filter->states[s].y2 = 0;
    }
}

int16_t iir_biquad_q15_process_sample(iir_biquad_q15_t *filter, int16_t input)
{
    if ((filter == NULL) || (filter->coeffs == NULL) ||
        (filter->states == NULL) || (filter->num_stages == 0U))
    {
        return 0;
    }

    /* Promote Q15 input to Q30 (leaves +/- 2.0 dynamic headroom in int32_t) */
    int32_t x0 = (int32_t)input << 15;

    for (uint8_t s = 0U; s < filter->num_stages; s++)
    {
        const iir_biquad_coeffs_t *c  = &filter->coeffs[s];
        iir_biquad_state_t        *st = &filter->states[s];

        int64_t acc = (int64_t)c->b0 * x0
                    + (int64_t)c->b1 * st->x1
                    + (int64_t)c->b2 * st->x2
                    - (int64_t)c->a1 * st->y1
                    - (int64_t)c->a2 * st->y2;

        /* Q29 * Q30 = Q59 -> round-half-up and shift to Q30 */
        int64_t y_q30_64 = (acc + ((int64_t)1 << 28)) >> 29;
        int32_t y0       = dsp_sat_q31(y_q30_64);

        st->x2 = st->x1;
        st->x1 = x0;
        st->y2 = st->y1;
        st->y1 = y0;

        /* Pass full-precision Q30 output to next biquad stage */
        x0 = y0;
    }

    /* Convert final stage Q30 -> Q15 with rounding in 64-bit to avoid overflow */
    int64_t rounded_q15 = ((int64_t)x0 + ((int64_t)1 << 14)) >> 15;
    if (rounded_q15 > (int64_t)DSP_Q15_MAX)
    {
        return (int16_t)DSP_Q15_MAX;
    }
    if (rounded_q15 < (int64_t)DSP_Q15_MIN)
    {
        return (int16_t)DSP_Q15_MIN;
    }
    return (int16_t)rounded_q15;
}

void iir_biquad_q15_process_block(iir_biquad_q15_t *filter,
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
        out[i] = iir_biquad_q15_process_sample(filter, in[i]);
    }
}
