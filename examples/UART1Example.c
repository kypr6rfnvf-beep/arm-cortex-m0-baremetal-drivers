#include "NUC100Series.h"

void SYS_Clock_Init()
{
    //Unlock system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Turning on 12 Mhz External clock and wait till stable
    CLK -> PWRCON |= (0x01UL << 0);
    while(!(CLK -> CLKSTATUS & (0x01UL << 0)));

    //To configure PLL for 48 MHz and wait till the signal gets stable
    CLK -> PLLCON = CLK_PLLCON_48MHz_HXT;
    while(!(CLK -> CLKSTATUS & (0x01UL << 2)));

    //Selecting the PLL clock as the main clock
    CLK -> CLKSEL0 = ( CLK -> CLKSEL0 & ~(0x07UL << 0)) | (0x02UL << 0);
    CLK -> CLKDIV &= ~(0x0FUL << 0);

    //Refresh SystemCoreClock and CyclesPerUs after changing HCLK
    SystemCoreClockUpdate();

    //locking the system registers
    SYS -> REGWRPROT = 0x00;
}

void GPIO_Init()
{
    //Unlock System Registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Setting it as Alternate function
    SYS -> GPB_MFP &= ~(0x03UL << 4);
    SYS -> GPB_MFP |= (0x03UL << 4);

    //Setting the PB.4 as quasi Bidirectional Input and PB.5 as output Transmitter
    PB -> PMD &= ~(0x0FUL << 8);
    PB -> PMD |= (0x07UL << 8);

    //Setting up the led as an indicator
    SYS -> GPC_MFP &= ~(0x01UL << 12);
    PC -> PMD &= ~(0x03UL << 24);
    PC -> PMD |= (0x01UL << 24);
    PC -> DOUT |= (0x01UL << 12);

    SYS -> REGWRPROT = 0x00;
}

void UART1_Init()
{
    //Unlock System Registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Selecting the PLL Clock for the UART1 so that it receives the full 48MHz clock
    CLK -> CLKSEL1 = (CLK -> CLKSEL1 & ~(0x03UL << 24)) | (0x01UL << 24);
    CLK -> APBCLK |= (0x01UL << 17);
    CLK -> CLKDIV &= ~(0x0FUL << 8);

    //Locking System registers
    SYS -> REGWRPROT = 0x00;

    //Configuring line control register
    UART1 ->LCR = 0x03UL;

    //Confguring the fifo status register
    UART1 -> FCR= (0x03UL << 1);
    UART1 -> BAUD = 310;
}

uint8_t getChar()
{
    //wait till the Receiver buffer is empty
    while(UART1 -> FSR & (0x01UL << 14));
    return (uint8_t)(UART1 -> RBR);
}

void sendChar(uint8_t c)
{
    //wait till the trasmission buffer is full
    while(UART1 -> FSR & (0x01UL << 23));
    UART1 -> THR = c;
}

void UART1_SendString(const char *str)
{
    while(*str != '\0')
    {
        sendChar((uint8_t)*str);
        str++;
    }
}

int main(void)
{
    SYS_Clock_Init();
    GPIO_Init();
    UART1_Init();

    UART1_SendString("hello world");
    while(1)
    {
        uint8_t received = getChar();
        sendChar(received);
    }
}