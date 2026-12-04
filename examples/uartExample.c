#include "NUC100Series.h"

void SYS_Clock_Init()
{

    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    // wait till the 12 MHz External High Frequency clock is stable
    CLK -> PWRCON |= (0x01UL << 0);
    while(!(CLK -> CLKSTATUS & 0x01UL << 0));

    // wait until the PLL configured to 48 MHz become stable
    CLK -> PLLCON = CLK_PLLCON_48MHz_HXT;
    while(!(CLK -> CLKSTATUS & 0x01UL << 2));

    CLK -> CLKSEL0 = (CLK -> CLKSEL0 & ~(0x07UL << 0)) | (0x02UL << 0);
    CLK -> CLKDIV &= ~(0x0FUL << 0);

    SystemCoreClockUpdate();
    SYS -> REGWRPROT = 0x00;
}

void GPIO_Init()
{
    SYS -> GPB_MFP |= (0x01UL << 0) | (0x01UL << 1);
    PB -> PMD &= ~(0x0FUL << 0);
    PB -> PMD |= (0x04UL << 0) ;

    SYS -> GPC_MFP &= ~(0x01UL << 12);
    PC -> PMD &= ~(0x03UL << 24);
    PC -> PMD |= (0x01UL << 24);
    PC -> DOUT |= (0x01UL << 12);
}

void UART0_Init()
{
    //need to set gate clock and select mux for 48 MHz Core Clock
    CLK -> CLKSEL1 = (CLK -> CLKSEL1 & ~(0x03UL << 24 )) | (0x01UL << 24);
    CLK -> APBCLK |= (0x01UL << 16);
    CLK -> CLKDIV &= ~(0x0FUL << 8);

    UART0 -> FCR = (0x01UL << 1) | (0x01UL << 2);
    UART0 -> LCR = 0x03;
    UART0 -> BAUD =  310;

    UART0->MCR |= (1UL << 4); // Enable internal UART0 loopback
}

void UART0_SendChar(uint8_t c)
{
    while((UART0 -> FSR & (0x01UL << 23)));
    UART0 -> THR = c;
}

uint8_t UART0_GetChar(void)
{
    while((UART0 -> FSR & (0x01UL << 14)));
    return (uint8_t)(UART0 -> RBR);
}

void UART0_SendString(const char *str)
{
    while(*str != '\0')
    {
        UART0_SendChar((uint8_t)*str++);
    }
}

int main(void)
{
    SYS_Clock_Init();
    GPIO_Init();
    UART0_Init();

    const char str[] = "hello";
    uint8_t passed = 1;
    for(uint8_t i = 0; i < sizeof(str) - 1; i++)
    {
        UART0_SendChar((uint8_t)str[i]);
        uint8_t received = UART0_GetChar();
        if(received != (uint8_t)str[i])
        {
            passed = 0;
            break;
        }
    }

    while(1)
    {
        if(passed)
        {
            PC -> DOUT ^= (0x01UL << 12);
            for (volatile uint32_t d = 0; d < 500000; d++);
        }
        else
        {
            PC -> DOUT |= (0x01UL << 12);
        }
    }
}