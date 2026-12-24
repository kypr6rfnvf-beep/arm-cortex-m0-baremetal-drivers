#include "median_filter.h"
#include <stddef.h>

/**
 * @brief Return the median of three 32-bit signed values using 3 comparisons.
 */
static int32_t median3_of_three(int32_t a, int32_t b, int32_t c)
{
    if (a > b)
    {
        int32_t tmp = a;
        a = b;
        b = tmp;
    }
    if (b > c)
    {
        int32_t tmp = b;
        b = c;
        c = tmp;
    }
    if (a > b)
    {
        int32_t tmp = a;
        a = b;
        b = tmp;
    }
    return b;
}

void median3_init(median3_t *filter)
{
    if (filter == NULL)
    {
        return;
    }

    filter->x1          = 0U;
    filter->x2          = 0U;
    filter->output      = 0U;
    filter->initialized = false;
}

uint16_t median3_update(median3_t *filter, uint16_t raw_sample)
{
    if (filter == NULL)
    {
        return 0U;
    }

    if (!filter->initialized)
    {
        filter->x1          = raw_sample;
        filter->x2          = raw_sample;
        filter->output      = raw_sample;
        filter->initialized = true;
        return raw_sample;
    }

    uint16_t med = (uint16_t)median3_of_three(
        (int32_t)filter->x2, (int32_t)filter->x1, (int32_t)raw_sample);

    filter->x2     = filter->x1;
    filter->x1     = raw_sample;
    filter->output = med;

    return med;
}

uint16_t median3_get(const median3_t *filter)
{
    if (filter == NULL)
    {
        return 0U;
    }

    return filter->output;
}

void median3_process_block(median3_t *filter,
                           const uint16_t *in,
                           uint16_t *out,
                           uint32_t len)
{
    if ((filter == NULL) || (in == NULL) || (out == NULL))
    {
        return;
    }

    for (uint32_t i = 0U; i < len; i++)
    {
        out[i] = median3_update(filter, in[i]);
    }
}

void median3_q15_init(median3_q15_t *filter)
{
    if (filter == NULL)
    {
        return;
    }

    filter->x1          = 0;
    filter->x2          = 0;
    filter->output      = 0;
    filter->initialized = false;
}

int16_t median3_q15_update(median3_q15_t *filter, int16_t sample_q15)
{
    if (filter == NULL)
    {
        return 0;
    }

    if (!filter->initialized)
    {
        filter->x1          = sample_q15;
        filter->x2          = sample_q15;
        filter->output      = sample_q15;
        filter->initialized = true;
        return sample_q15;
    }

    int16_t med = (int16_t)median3_of_three(
        (int32_t)filter->x2, (int32_t)filter->x1, (int32_t)sample_q15);

    filter->x2     = filter->x1;
    filter->x1     = sample_q15;
    filter->output = med;

    return med;
}

int16_t median3_q15_get(const median3_q15_t *filter)
{
    if (filter == NULL)
    {
        return 0;
    }

    return filter->output;
}

void median3_q15_process_block(median3_q15_t *filter,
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
        out[i] = median3_q15_update(filter, in[i]);
    }
}
