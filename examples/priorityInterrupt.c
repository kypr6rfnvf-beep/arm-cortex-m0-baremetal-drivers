#include "NUC100Series.h"

void SYS_Clock_Init()
{
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    CLK -> PWRCON |= (0x01UL << 0);
    while(!(CLK -> CLKSTATUS & (0x01UL << 0)));
    CLK -> PLLCON = CLK_PLLCON_48MHz_HXT;
    while(!(CLK -> CLKSTATUS & (0x01UL << 2)));

    CLK -> CLKSEL0 = (CLK -> CLKSEL0 & ~(0x07UL << 0)) | (0x02UL << 0);
    CLK -> CLKDIV &= ~(0x0FUL << 0);

    SystemCoreClockUpdate();
    SYS -> REGWRPROT = 0x00;
}

void EINT1_IRQHandler()
{
    if(PB -> ISRC & (0x01UL << 15))
    {
        PB -> ISRC = (0x01UL << 15);
        PC -> DOUT ^= (0x01UL << 12);
    }
}

void TMR0_IRQHandler(void)
{
    if(TIMER0->TISR & (0x01UL << 0))
    {
        PC -> DOUT ^= (0x01UL << 13);
        TIMER0->TISR = (0x01UL << 0);
    }
}

void GPIO_Init()
{

    SYS -> GPB_MFP |= (0x01UL << 15);
    SYS -> ALT_MFP &= ~(0x01UL << 24);
    SYS -> GPC_MFP &= ~(0x01UL << 12);
    SYS -> GPC_MFP &= ~(0x01UL << 13);

    PC -> PMD &= ~(0x03UL << 26);
    PC -> PMD |= (0x01UL << 26);
    PC -> DOUT |= (0x01UL << 13);

    PC -> PMD &= ~(0x03UL << 24);
    PC -> PMD |= (0x01UL << 24);
    PC -> DOUT |= (0x01UL << 12);

    PB -> PMD &= ~(0x03UL << 30);
    PB -> PMD |= (0x03UL << 30);

    GPIO -> DBNCECON = (0x08UL << 0 ) | (0x01UL << 4);
    PB -> DBEN |= (0x01UL << 15);

    NVIC_SetPriority(EINT1_IRQn,2);

    PB -> IMD &= ~(0x01UL << 15);
    PB -> IEN |= (0x01UL << 15);
    PB -> ISRC = (0x01UL << 15);

    NVIC_ClearPendingIRQ(EINT1_IRQn);
    NVIC_EnableIRQ(EINT1_IRQn);
}

void Timer0_Init()
{
    CLK -> CLKSEL1 = (CLK -> CLKSEL1 & ~(0x07UL << 8)) | (0x02UL << 8);
    CLK -> APBCLK |= (0x01UL << 2);
    TIMER0 -> TCSR |= (0x01UL << 26);
    while(TIMER0 -> TCSR & (0x01UL << 26));
    NVIC_SetPriority(TMR0_IRQn,1);
    TIMER0 -> TISR = (0x01UL << 0);
    TIMER0 -> TCMPR = 1000000UL;
    TIMER0->TCSR = (1UL << 30) | (1UL << 27) | (47UL << 0) | (1UL << 29) | (1UL << 16);
    NVIC_ClearPendingIRQ(TMR0_IRQn);
    NVIC_EnableIRQ(TMR0_IRQn);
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
