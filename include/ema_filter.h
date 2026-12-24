#ifndef EMA_FILTER_H
#define EMA_FILTER_H
#include <stdint.h>

typedef struct{
    int32_t state_q30;
    int16_t alpha_q15;
}ema_t;

void ema_init(ema_t *filter, int16_t alpha_q15);
int16_t ema_update(ema_t *filter, int16_t sample_q15);
int16_t ema_get(const ema_t *filter);
void ema_process_block(ema_t *filter, const int16_t *in, int16_t *out, uint32_t len);

#endif