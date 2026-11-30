#include "NUC100Series.h"

void SYS_Clock_Init()
{
    /* unlock write protected registers ( REGWRPROT @0X5000_0100 )*/
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0X88;

    CLK -> PWRCON |= (0x01UL << 0);
    while(!(CLK -> CLKSTATUS & (0x01UL << 0)));
    CLK->PLLCON = CLK_PLLCON_PD_Msk;
    CLK->PLLCON = CLK_PLLCON_48MHz_HXT;
    while (!(CLK->CLKSTATUS & (0x01UL << 2)));
    CLK -> CLKSEL0 = (CLK -> CLKSEL0 & ~(0x07UL << 0)) | (0x02UL << 0);
    CLK -> CLKDIV &= ~(0x0FUL << 0);

    SystemCoreClockUpdate();
    SYS -> REGWRPROT = 0x00;
}
int main()
{
    SYS_Clock_Init();
    PC -> PMD &= ~(0x3UL << 24);
    PC -> PMD |= (0x1UL << 24);
    PC -> DOUT &= ~(0x1UL << 12);
    while(1){
        PC -> DOUT ^= (0x1UL << 12);
        for(volatile uint32_t delay = 0; delay < 1000000UL; ++delay){
            // Busy wait; timing depends on compiler settings and clock speed.
        }
    }
}