#include "NUC100Series.h"

#define CLOCK_MODE 1

void SYS_Clock_Init()
{
    /* unlock write protected registers ( REGWRPROT @0X5000_0100 )*/
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0X88;

    if(CLOCK_MODE == 0)
    {
        /* 12Mhz clock  */
        CLK -> PWRCON |= (0x1UL << 0);
        while(!(CLK -> CLKSTATUS & (0x1UL << 0)));
        CLK -> CLKSEL0 &= ~(0x7UL << 0);
        CLK -> CLKDIV &= ~(0xFUL << 0);
    }
    else if(CLOCK_MODE == 1)
    {
        /* 22.1184 Mhz Internal High Frequency clock */
        CLK -> PWRCON |= (0x01UL << 2);
        while(!(CLK -> CLKSTATUS & (0x01UL << 4)));
        CLK -> CLKSEL0 = (CLK -> CLKSEL0 & ~(0x7UL << 0)) | (0x7UL << 0);
        CLK -> CLKDIV &= ~(0xFUL << 0);
    }
    /* 1. Update SystemCoreClock from 22118400 to 12000000 when mode is 1*/
    SystemCoreClockUpdate();

    /* 2. Re-lock write-protected registers */
    SYS->REGWRPROT = 0x00;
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