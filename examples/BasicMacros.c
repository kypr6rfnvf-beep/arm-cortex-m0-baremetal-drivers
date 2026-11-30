#include "NUC100Series.h"
int main(void)
{
    PC -> PMD = (PC -> PMD & ~(3UL << 26)) | (1UL << 26);
    PC -> DOUT &= ~(1UL << 13);
    while(1)
    {
        PC -> DOUT ^= (1UL << 13);
        for(volatile uint32_t i =0;i < 500000UL ;i++ );
    }
}