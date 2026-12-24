#include <stddef.h>
#include <stdint.h>
#include "moving_average.h"

void moving_avg_init(moving_avg_t *filter)
{
    if (filter == NULL)
    {
        return;
    }

    filter->index = 0U;
    filter->count = 0U;
    filter->sum   = 0U;

    for (uint32_t i = 0U; i < MOVING_AVG_WINDOW_SIZE; i++)
    {
        filter->circular_buffer[i] = 0U;
    }
}

uint16_t moving_avg_get(const moving_avg_t *filter)
{
    if ((filter == NULL) || (filter->count == 0U))
    {
        return 0U;
    }

    if (filter->count >= MOVING_AVG_WINDOW_SIZE)
    {
        return (uint16_t)((filter->sum + (MOVING_AVG_WINDOW_SIZE >> 1U)) / MOVING_AVG_WINDOW_SIZE);
    }

    return (uint16_t)((filter->sum + ((uint32_t)filter->count >> 1U)) / filter->count);
}

uint16_t moving_avg_update(moving_avg_t *filter, uint16_t raw_sample)
{
    if (filter == NULL)
    {
        return 0U;
    }

    if (filter->index >= MOVING_AVG_WINDOW_SIZE)
    {
        filter->index = 0U;
    }

    if (filter->count >= MOVING_AVG_WINDOW_SIZE)
    {
        filter->sum -= filter->circular_buffer[filter->index];
    }
    else
    {
        filter->count++;
    }

    filter->circular_buffer[filter->index] = raw_sample;
    filter->sum += raw_sample;
    filter->index++;
    if (filter->index >= MOVING_AVG_WINDOW_SIZE)
    {
        filter->index = 0U;
    }

    return moving_avg_get(filter);
}

void moving_avg_process_block(moving_avg_t *filter,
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
        out[i] = moving_avg_update(filter, in[i]);
    }
}
