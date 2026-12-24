#include <stddef.h>
#include <stdint.h>
#include "ema_filter.h"
#include "dsp_q15.h"

void ema_init(ema_t *filter, int16_t alpha_q15)
{
    if (filter == NULL)
    {
        return;
    }

    if (alpha_q15 < 1)
    {
        alpha_q15 = 1;
    }
    filter->alpha_q15 = alpha_q15;
    filter->state_q30 = 0;
}

int16_t ema_update(ema_t *filter, int16_t sample_q15)
{
    if (filter == NULL)
    {
        return 0;
    }

    int64_t err_q30 = (int64_t)sample_q15 * 32768 - (int64_t)filter->state_q30;
    int64_t delta_q30 = (err_q30 * (int64_t)filter->alpha_q15 + (1LL << 14)) >> 15;
    filter->state_q30 = dsp_sat_q31((int64_t)filter->state_q30 + delta_q30);
    return ema_get(filter);
}

int16_t ema_get(const ema_t *filter)
{
    if (filter == NULL)
    {
        return 0;
    }

    return dsp_q30_to_q15_sat(filter->state_q30);
}

void ema_process_block(ema_t *filter, const int16_t *in, int16_t *out, uint32_t len)
{
    if ((filter == NULL) || (in == NULL) || (out == NULL))
    {
        return;
    }

    for (uint32_t i = 0U; i < len; i++)
    {
        out[i] = ema_update(filter, in[i]);
    }
}