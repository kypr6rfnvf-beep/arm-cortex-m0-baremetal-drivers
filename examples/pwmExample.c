#include "NUC100Series.h"

void SYS_Clock_Init()
{
    //Unlocking the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    /*
    1. Enable the 12 MHz High Frequency External crystal.
    2. Wait for clock to become stable
    */
    CLK -> PWRCON |= (0x01UL << 0);
    while(!(CLK -> CLKSTATUS & (0x01UL << 0)));

    /*
    1. configure the PLL to generate the 48MHz clock
    2. Waiting till the clock is stable
    */
    CLK -> PLLCON = CLK_PLLCON_48MHz_HXT;
    while(!(CLK -> CLKSTATUS & (0x01UL << 2)));

    CLK -> CLKSEL0 = ( CLK -> CLKSEL0 & ~(0x07UL << 0) ) | (0x02UL << 0);
    CLK -> CLKDIV &= ~(0x0FUL << 0);

    SystemCoreClockUpdate();

    SYS -> REGWRPROT = 0x00;

}

void GPIO_Init()
{
    //unlocking the system register
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Configuring the PA.12 as PWM0 as Alternate Function pin no alt MFP needed
    SYS -> GPA_MFP |= (0x01UL << 12);

    //Configuring PC.12 as GPIO Pin
    SYS -> GPC_MFP &= ~(0x01UL << 12);

    //locking system register
    SYS -> REGWRPROT = 0x00;

    //Configuring the PA.12 pin as Output pin
    PA -> PMD &= ~(0x03UL << 24);
    PA -> PMD |= (0x01UL << 24);

    //Configuring the PC.12 as Input pin
    PC -> PMD &= ~(0x03UL << 24);
}

void PWM0_Init()
{
    //unlocking the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Selecting the 48Mhz clock for the PWM0 unit
    CLK -> CLKSEL1 = (CLK -> CLKSEL1 & ~(0x03UL << 28)) | (0x02UL << 28);
    CLK -> APBCLK |= (0x01UL << 20);

    //locking the system register
    SYS -> REGWRPROT = 0x00;

    //Configuring the PWM pre - scalar register
    PWMA -> PPR = (239U << 0);

    //Configuring the clock select register
    PWMA -> CSR = (PWMA -> CSR & ~(0x07UL << 0)) | (0x03UL << 0);

    // 1. Configure mode, non-inverted, and enable Channel 0 FIRST
    PWMA->PCR &= ~(0x01UL << 2);                      // Non-inverted
    PWMA->PCR |= (0x01UL << 3) | (0x01UL << 0);       // Auto-reload + CH0EN

    // 2. Load Period and Duty registers AFTER CH0EN is active
    PWMA->CNR0 = 12499;
    PWMA->CMR0 = 6249;

    // 3. Enable PWM0 output pin
    PWMA->POE |= (0x01UL << 0);
}

void changeDutyCycle(uint8_t dutyPercent)
{
    if(dutyPercent == 0)
    {
        PWMA -> POE &= ~(0x01UL << 0);
        return;
    }
    if (dutyPercent > 100)
    {
        dutyPercent = 100;
    }
    uint32_t periodTicks = (PWMA -> CNR0) + 1UL;
    PWMA -> CMR0 = ((periodTicks * dutyPercent)/(100UL)) - 1UL;
    PWMA -> POE |= (0x01UL << 0);
}

int main()
{
    SYS_Clock_Init();
    GPIO_Init();
    PWM0_Init();
    changeDutyCycle(70);
    while(1)
    {

    }
}