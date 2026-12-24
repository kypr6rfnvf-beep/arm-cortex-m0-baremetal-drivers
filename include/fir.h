#ifndef FIR_H
#define FIR_H

#include <stdint.h>
typedef struct
{
    const int16_t *coeffs;
    uint16_t num_taps;
    int16_t *state;
    uint16_t head;
}fir_t;

void fir_init(fir_t *filter, const int16_t *coefficients, int16_t *state, uint16_t num_taps);
int16_t fir_update(fir_t * filter , int16_t sample_q15);
void fir_process_block(fir_t *filter,const int16_t *in,int16_t *out,uint32_t len);

#endif