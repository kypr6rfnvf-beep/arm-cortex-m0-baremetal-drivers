#include "NUC100Series.h"

#define LED_PIN          (1UL << 12)
#define LED_MODE_MASK    (3UL << 24)
#define LED_OUTPUT_MODE  (1UL << 24)

int main(void)
{
    /* Assumes the Nu-LB-NUC140 red LED is connected to active-low PC12. */
    SYS->GPC_MFP &= ~LED_PIN;  // Select GPIO function for PC12

    PC->DOUT |= LED_PIN;       // Active-low LED: high means off
    PC->PMD = (PC->PMD & ~LED_MODE_MASK) | LED_OUTPUT_MODE;
    PC->DOUT ^= LED_PIN;
    for (;;) {
        //PC->DOUT ^= LED_PIN;   // Toggle PC12 using XOR

        for (volatile uint32_t delay = 0; delay < 1000000UL; ++delay) {
            // Busy wait; timing depends on compiler settings and clock speed.
        }
    }
}
