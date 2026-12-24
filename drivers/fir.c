#include "fir.h"
#include "dsp_q15.h"
#include <stdint.h>
#include <stddef.h>

void fir_init(fir_t *filter, const int16_t *coeffs, int16_t *state, uint16_t num_taps)
{
    if(filter == NULL || coeffs == NULL || state == NULL || num_taps == 0) return;
    filter -> head = 0U;
    filter -> coeffs = coeffs;
    filter -> state = state;
    filter -> num_taps = num_taps;
    for(uint16_t i = 0; i < filter -> num_taps ; i++ )
    {
        filter -> state[i] = 0;
    }
}

int16_t fir_update(fir_t *filter, int16_t sample_q15)
{
    if (filter == NULL || filter->num_taps == 0U || filter->coeffs == NULL || filter->state == NULL)
    {
        return 0;
    }

    if (filter->head >= filter->num_taps)
    {
        filter->head = 0U;
    }

    // Placing the value in the buffer
    filter->state[filter->head] = sample_q15;

    // Performing convolution
    int64_t acc = 0;
    for (uint16_t i = 0U; i < filter->num_taps; i++)
    {
        int32_t idx = (int32_t)filter->head - (int32_t)i;
        if (idx < 0)
        {
            idx += (int32_t)filter->num_taps;
        }
        acc += (int32_t)filter->state[idx] * (int32_t)filter->coeffs[i];
    }

    // Updation of the head
    filter->head++;
    if (filter->head >= filter->num_taps)
    {
        filter->head = 0U;
    }
    return dsp_q30_to_q15_sat(acc);
}

void fir_process_block(fir_t *filter,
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
        out[i] = fir_update(filter, in[i]);
    }
}