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

void SysTick_Handler(void)
{
    static uint32_t counter = 0;
    if(SysTick->CTRL & (0x01UL << 16))
    {
        if(++counter >= 1000UL)
        {
            counter = 0;
            PC -> DOUT ^= (0x01UL << 12);
        }
    }
}

void SYS_Tick_Init()
{
    SysTick -> CTRL |= (0x01 << 2);
    SysTick -> LOAD = 48000UL - 1;
    SysTick -> VAL = 0;
    SysTick -> CTRL |= (0x01 << 0) | (0x01 << 1);
}
void GPIO_Init()
{
    PC -> PMD &= ~(0x03UL << 24);
    PC -> PMD |= (0x01UL << 24);
    PC -> DOUT &= ~(0x01UL << 12);
}
int main(void)
{
    SYS_Clock_Init();
    GPIO_Init();
    SYS_Tick_Init();
    while(1)
    {

    }
}