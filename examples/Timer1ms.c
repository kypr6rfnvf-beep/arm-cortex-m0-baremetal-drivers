#include "NUC100Series.h"

/* Generates a Clock frequency of 48MHz*/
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

void Timer_Init(void)
{
    /* 1. Select HCLK (48 MHz -> 010b) as Timer 0 clock source BEFORE gating on */
    CLK->CLKSEL1 = (CLK->CLKSEL1 & ~(0x07UL << 8)) | (0x02UL << 8);

    /* 2. Enable Timer 0 peripheral clock gate */
    CLK->APBCLK |= (0x01UL << 2);

    /* 3. Reset Timer 0 counter and prescaler */
    TIMER0->TCSR |= (0x01UL << 26);
    while (TIMER0->TCSR & (0x01UL << 26));

    /* 4. Clear stale Timer Interrupt Flag (W1C) */
    TIMER0->TISR = (0x01UL << 0);

    /* 5. Set compare value BEFORE starting timer */
    TIMER0->TCMPR = 1000UL;

    /* 6. Start Timer 0: CEN (bit 30) | Periodic MODE (01b at bit 27) | PRESCALE = 47 */
    TIMER0->TCSR = (1UL << 30) | (1UL << 27) | (47UL << 0) | (1UL << 29);
}

/* Initializes GPIO pin PC.12 as output and sets it low */
void GPIO_Init()
{
    SYS->GPC_MFP &= ~(1UL << 12);
    PC -> PMD &= ~(0x3UL << 24);
    PC -> PMD |= (0x1UL << 24);
    PC -> DOUT &= ~(0x1UL << 12);
}

int main()
{
    SYS_Clock_Init();
    GPIO_Init();
    Timer_Init();
    while(1)
    {
        if(TIMER0->TISR & (0x01UL << 0)) // Check if Timer 0 interrupt flag is set
        {
            TIMER0->TISR = (0x01UL << 0); // Clear Timer 0 interrupt flag
            PC->DOUT ^= (0x1L << 12); // Toggle PC.12 output
        }
    }
}