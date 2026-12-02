#include "NUC100Series.h"
void SYS_Clock_Init()
{

    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    CLK -> PWRCON |= (0x01UL << 0);
    while(!(CLK -> CLKSTATUS & (0x01UL << 0)));

    /* setting up the PLL to 48 MHz */
    CLK -> PLLCON = CLK_PLLCON_48MHz_HXT;
    while(!(CLK -> CLKSTATUS & (0x01UL << 2)));

    CLK -> CLKSEL0 = (CLK -> CLKSEL0 & ~(0x07UL << 0)) | (0x02UL << 0);
    CLK -> CLKDIV &= ~(0x0FUL << 0);
    
    SystemCoreClockUpdate();
    SYS -> REGWRPROT = 0x00;

}

void GPIO_Init()
{
    PC -> PMD &= ~(0x03UL << 24);
    PC -> PMD |= (0x01UL << 24);
    PC -> DOUT &= ~(0x01UL << 12);
}

void TMR0_IRQHandler(void)
{
    if(TIMER0->TISR & (0x01UL << 0))
    {
        PC -> DOUT ^= (0x01UL << 12);
        TIMER0->TISR = (0x01UL << 0);
    }
}

void Timer0_Init()
{
    
    CLK -> CLKSEL1 = (CLK -> CLKSEL1 & ~(0x07UL << 8)) | (0x02UL << 8);
    CLK -> APBCLK |= (0x01UL << 2); 

    TIMER0 -> TCSR |= (0x01UL << 26);
    while(TIMER0 -> TCSR & (0x01UL << 26));
    TIMER0 -> TISR = (0x01UL << 0);
    TIMER0 -> TCMPR = 1000000UL;

    NVIC_ClearPendingIRQ(TMR0_IRQn);
    NVIC_EnableIRQ(TMR0_IRQn);

    TIMER0->TCSR = (1UL << 30) | (1UL << 27) | (47UL << 0) | (1UL << 29);
}

int main(void)
{
    SYS_Clock_Init();
    GPIO_Init();
    Timer0_Init();
    while(1)
    {

    }
}