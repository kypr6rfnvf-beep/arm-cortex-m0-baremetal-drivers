#ifndef MOVING_AVERAGE_H
#define MOVING_AVERAGE_H

#define MOVING_AVG_WINDOW_SIZE 8U

#include <stdint.h>

typedef struct
{
    uint16_t circular_buffer[MOVING_AVG_WINDOW_SIZE];
    uint32_t index;
    uint32_t sum;
    uint16_t count;
} moving_avg_t;

void moving_avg_init(moving_avg_t *filter);
uint16_t moving_avg_update(moving_avg_t *filter, uint16_t raw_sample);
uint16_t moving_avg_get(const moving_avg_t *filter);
void moving_avg_process_block(moving_avg_t *filter,
                              const uint16_t *in,
                              uint16_t *out,
                              uint32_t len);

#endif
