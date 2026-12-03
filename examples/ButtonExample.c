#include "NUC100Series.h"
void SYS_Clock_Init()
{
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    CLK -> PWRCON |= (0x01UL << 0);
    while(!(CLK -> CLKSTATUS & 0x01UL << 0));
    CLK -> PLLCON = CLK_PLLCON_48MHz_HXT;
    while(!(CLK -> CLKSTATUS & 0x01UL << 2));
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
 
void GPIO_Init()
{
    SYS -> GPB_MFP |= (0x01UL << 15);
    SYS -> ALT_MFP &= ~(0x01UL << 24);
    SYS -> GPC_MFP &= ~(0x01UL << 12);

    // SET PB.15 as input mode and PB.12 as output mode
    PB -> PMD &= ~(0x03UL << 30);
    PB -> PMD |= (0x03UL << 30);
    PC -> PMD &= ~(0x03UL << 24);
    PC -> PMD |= (0x01UL << 24);
    PC -> DOUT &= ~(0x01UL << 12);

    GPIO ->DBNCECON = (0X08UL << 0) | (0x01UL << 4);
    PB ->DBEN |= (0x01UL << 15);

    PB -> ISRC = (0x01UL << 15);
    PB -> IMD &= ~(0x01UL << 15);
    PB -> IEN |= (0x01UL << 15);

    NVIC_ClearPendingIRQ(EINT1_IRQn);
    NVIC_EnableIRQ(EINT1_IRQn);
}

int main()
{
    SYS_Clock_Init();
    GPIO_Init();
    while(1)
    {

    }
}