#include "NUC100Series.h"

static volatile uint32_t t_rise = 0UL;
static volatile uint32_t t_fall = 0UL;
static volatile uint32_t captured = 0UL;
static volatile uint8_t capture_ready = 0U;

void SYS_Clock_Init()
{
    //Unlocking system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Enable the 12 MHz External Crystal and waiting till the clock is stable
    CLK -> PWRCON |= (0x01UL << 0);
    while(!(CLK -> CLKSTATUS & (0x01UL << 0)));

    //Configuring the PLL clock to set 48MHz frequency and waiting till the clock is stable
    CLK -> PLLCON = CLK_PLLCON_48MHz_HXT;
    while(!(CLK -> CLKSTATUS & (0x01UL << 2)));

    //selecting the PLL clock as the CPU clock
    CLK -> CLKSEL0 = (CLK -> CLKSEL0 & ~(0x07UL << 0)) | (0x02UL << 0);
    CLK -> CLKDIV &= ~(0x0FUL << 0);

    //updating the clock
    SystemCoreClockUpdate();

    SYS -> REGWRPROT = 0x00;
}

void GPIO_Init()
{
    //Unlocking the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //LED setting as GPIO pin
    SYS -> GPC_MFP &= ~(0x01UL << 12);

    //PB.4 RXD AND PB.5 TXD
    SYS -> GPB_MFP &= ~(0x03UL << 4);
    SYS -> GPB_MFP |= (0x03UL << 4);
    
    //for PB.8 TM0 pin configured as alternate function
    SYS -> GPB_MFP &= ~(0x01UL << 8);
    SYS -> GPB_MFP |= (0x01UL << 8);
    SYS->ALT_MFP &= ~(1UL << 29);

    //Configuring the PE.5 pin as ALternate function
    SYS -> GPE_MFP |= (0x01UL << 5);

    // Required on NUC140 to route T1EX to PE.5 
    SYS->ALT_MFP |= (1UL << 25); 

    SYS -> REGWRPROT = 0x00;

    //Setting the PB.4 RXD pin as Bidirectional quasi and PB.5 TXD pin as Output pin
    PB -> PMD &= ~(0x0FUL << 8);
    PB -> PMD |=  (0x07UL << 8);

    //Configuring the PC pin as input pin
    PC -> PMD &= ~(0x03UL << 24);

    //Configuring the PB.8 TM0 pin as output
    PB -> PMD = ( PB -> PMD & ~(0x03UL << 16)) | (0x01UL << 16);

    //Configuring PE.5 as Input
    PE -> PMD &= ~(0x03UL << 10);

}

void TMR0_IRQHandler()
{
    if(TIMER0 -> TISR & (0x01UL << 0))
    {
        TIMER0 -> TISR = (0x01UL << 0);
    }
}

void Timer0_Init()
{
    //Unlocking the system register
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //selecting the PLL clock for the timer1 and enable the gate
    CLK -> CLKSEL1 = (CLK -> CLKSEL1 & ~(0x07UL << 8)) | (0x02UL << 8);
    CLK -> APBCLK |= (0x01UL << 2);

    //locking the system registers
    SYS -> REGWRPROT = 0x00;

    //Resetting stale Interrupt flag by Write to Clear.
    TIMER0 -> TCSR = (0x01UL << 26);
    while(TIMER0 -> TCSR & (0x01UL << 26));

    //clearing the stale timer1 Interrupt register
    TIMER0 -> TISR = 0x01;

    TIMER0 ->TCMPR = 700000UL;

    TIMER0 -> TCSR = (1UL << 30) | (1UL << 29) | (47UL << 0) | (2UL << 27);

    NVIC_ClearPendingIRQ(TMR0_IRQn);
    NVIC_EnableIRQ(TMR0_IRQn);

}

void TMR1_IRQHandler()
{
    if(TIMER1 -> TEXISR & (0x01UL << 0))
    {
        uint32_t cap = TIMER1 -> TCAP & 0x00FFFFFFUL;
        TIMER1 -> TEXISR = 0x01;
        if(PE -> PIN & (0x01UL << 5))
        {
            t_rise = cap;
        }
        else
        {
            t_fall = cap;
            captured = ( t_fall - t_rise ) & (0x00FFFFFFUL);
            capture_ready = 1U;
        }
    }
}

void Timer1_Init()
{
    //Unlocking system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Selecting the core clock as the Timer1 Clock
    CLK -> CLKSEL1 = (CLK -> CLKSEL1 & ~(0x07UL << 12)) | (0x02UL << 12);
    CLK -> APBCLK |= (0x01UL << 3);

    //locking the system register
    SYS -> REGWRPROT = 0x00;

    TIMER1 -> TCSR = (0x01UL << 26);
    while(TIMER1 -> TCSR & (0x01UL << 26)); 

    //Clearing the stale Interupt flag By write to clear
    TIMER1 -> TEXISR = 0x01;

    //Setting the timer TCMPR TO max 24 bit value
    TIMER1 -> TCMPR = 0x00FFFFFFUL;

    /*
    1. Counter Enable
    2. Continuous mode selected
    3. prescale set to 47
    */
    TIMER1 -> TCSR = (47UL << 0) | (1UL << 30) | (3UL << 27);

    // TEXIEN (bit 5) | RSTCAPSEL = 0 (free-running) | TEXEN (bit 3) | Both edges (2UL << 1)
    TIMER1 ->TEXCON = (1UL << 3) | (1UL << 5 ) | (2UL << 1);

    NVIC_ClearPendingIRQ(TMR1_IRQn);
    NVIC_EnableIRQ(TMR1_IRQn);
}

void UART1_Init()
{
    //Unlocking the system register
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Enabling the HCLK for the UART
    CLK -> CLKSEL1 = (CLK ->CLKSEL1 & ~(0x03UL << 24)) | (0x01UL << 24);
    CLK -> APBCLK |= (0x01UL << 17);

    SYS -> REGWRPROT = 0x00;
    
    //Setting up the clock divider to 1
    CLK -> CLKDIV &= ~(0x0FUL << 8);

    //Flushing the old values in the TX AND RX FIFO
    UART1 -> FCR = (0x03UL << 1);

    // 8 bit data + 1 stop bits
    UART1 -> LCR = 0x03UL;

    //Setting the baud rate
    UART1 -> BAUD = 310UL;
}

void UART1_SendChar(uint8_t c)
{
    while(UART1 ->FSR & (0x01UL << 23));
    UART1 -> THR = c;
}

void UART1_SendString(const char *str)
{
    while(*str != '\0')
    {
        UART1_SendChar((uint8_t) *str);
        str++;
    }
}

void UART1_SendUInt32(uint32_t val)
{
    char buf[11];
    int i = 10;
    buf[i] = '\0';
    
    if(val == 0)
    {
        UART1_SendChar('0');
        return;
    }
    while(val > 0 && i > 0)
    {
        i--;
        buf[i] = (char)('0' + (val % 10UL));
        val /= 10UL;
    }
    UART1_SendString(&buf[i]);
}

uint8_t UART1_receiveChar()
{
    while(UART1 -> FSR & (0x01UL << 14));
    return (uint8_t)(UART1 -> RBR);
}

int main()
{
    SYS_Clock_Init();
    GPIO_Init();
    Timer0_Init();
    Timer1_Init();
    UART1_Init();
    while(1)
    {
        if(capture_ready)
        {
            uint32_t width_us = captured;
            capture_ready = 0U;

            UART1_SendString("Pulse Width: ");
            UART1_SendUInt32(width_us);
            UART1_SendString(" us\r\n");
        }
    }
}