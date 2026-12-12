#include "NUC100Series.h"

static volatile uint32_t t_rise = 0UL;
static volatile uint32_t t_fall = 0UL;
static volatile uint32_t captured = 0UL;
static volatile uint8_t capture_ready = 0U;

void SYS_Clock_Init()
{
    //unlocking the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Power on the 12MHz High Frequency Crystal and wait until clock is stable
    CLK -> PWRCON |= (0x01UL << 0);
    while(!(CLK -> CLKSTATUS & (0x01UL << 0)));

    //Configure the PLL clock to generate 48 MHz clock and wait till clock is stable
    CLK -> PLLCON = CLK_PLLCON_48MHz_HXT;
    while(!(CLK -> CLKSTATUS & (0x01UL << 2)));

    // Select PLL as HCLK source and set HCLK divider to 1 (HCLK_N = 0)
    CLK -> CLKSEL0 = (CLK -> CLKSEL0 & ~(0x07UL << 0)) | (0x02UL << 0);
    CLK -> CLKDIV &= ~(0x0FUL << 0); 

    //clock update
    SystemCoreClockUpdate();

    //locking the system registers
    SYS -> REGWRPROT = 0x00;
}

void Uart1_Init()
{
    //Unlocking the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Selecting the core clock as the UART clock
    CLK -> CLKSEL1 = (CLK -> CLKSEL1 & ~(0x03UL << 24)) | (0x01UL << 24);
    CLK -> APBCLK |= (0x01UL << 17);
    CLK -> CLKDIV &= ~(0x0FUL << 8);

    //Locking the system registers
    SYS -> REGWRPROT = 0x00;

    UART1 -> FCR = (0x03UL << 1);
    UART1 -> LCR = (0X03UL << 0);
    UART1 -> BAUD = 310;
}

void GPIO_Init()
{
    //Unlocking the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Configuring PA.12 as Alternate function pin
    SYS -> GPA_MFP |= (0x01UL << 12);

    //Configuring the PE.5 as Alternate function pin T1EX
    SYS -> GPE_MFP |= (0x01UL << 5);
    SYS->ALT_MFP |= (1UL << 25); 

    //Configuring the PB.4 (RXD1) and PB.5 (TXD1) as Alternate function pin for UART
    SYS -> GPB_MFP &= ~(0x03UL << 4);
    SYS -> GPB_MFP |= (0x03UL << 4);

    //Configuring the PC.12 as GPIO pin
    SYS -> GPC_MFP &= ~(0x01UL << 12);

    //Locking the system registers
    SYS -> REGWRPROT = 0x00;

    //Configuring PC.12 as input
    PC -> PMD &= ~(0x03UL << 24);

    //Configuring the PB.4 as Input and PB.5 as Output
    PB -> PMD &= ~(0x0FUL << 8);
    PB -> PMD |= (0x04UL << 8);

    //Configuring the PE.5 as input
    PE -> PMD &= ~(0x03UL << 10);

    //Configuring the PA.12 pin as Output pin
    PA -> PMD &= ~(0x03UL << 24);
    PA -> PMD |= (0x01UL << 24);
}

void PWM0_Init()
{
    //unlocking the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Selecting the core clock as the pwm clock
    CLK -> APBCLK |= (0x01UL << 20);
    CLK -> CLKSEL1 = ( CLK -> CLKSEL1 & ~(0x03UL << 28)) | (0x02UL << 28);

    //Locking the system registers
    SYS -> REGWRPROT = 0x00;

    //configuring the PWM pre scale registers
    PWMA -> PPR = (239UL << 0);

    //configuring the clock select registers
    PWMA -> CSR = (0x03UL << 0);
    
    // Configuring the PWM control register: Non-inverted (bit 2 = 0), Auto-reload (bit 3 = 1), CH0EN (bit 0 = 1)
    PWMA->PCR &= ~(0x01UL << 2);
    PWMA->PCR |= (0x01UL << 3) | (0x01UL << 0);

    //Load Period and Duty registers AFTER CH0EN is active
    PWMA->CNR0 = 12499;
    PWMA->CMR0 = 6249;

    //Enable PWM0 output pin
    PWMA->POE |= (0x01UL << 0);
}

void TMR1_IRQHandler()
{
    if(TIMER1 -> TEXISR & (0x01UL << 0))
    {
        //Write to clear
        TIMER1 -> TEXISR = (0x01UL << 0);

        uint32_t cap = (TIMER1 -> TCAP) & (0x00FFFFFFUL);
        if(PE -> PIN & (0x01UL << 5))
        {
            t_rise = cap;
        }
        else
        {
            t_fall = cap;
            captured = (t_fall - t_rise) & (0x00FFFFFFUL);
            capture_ready = 1U;
        }
    }
}

//Configuring Timer1 as Input Capture
void Timer1_Init()
{
    //Unlocking the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //configuring the clock as the core clock
    CLK -> CLKSEL1 = ( CLK -> CLKSEL1 & ~(0x07UL << 12)) | (0x02UL << 12);
    CLK -> APBCLK |= (0x01UL << 3);

    //locking the system registers
    SYS -> REGWRPROT = 0x00;

    //Clearing the stale Timer External Interrupt Source Register
    TIMER1 -> TEXISR = (0x01UL << 0);

    //reset and clear the counter and prescale register
    TIMER1 -> TCSR = (0x01UL << 26);
    while(TIMER1 -> TCSR & (0x01UL << 26));

    TIMER1 -> TCMPR = 0x00FFFFFFUL;

    TIMER1 -> TCSR = (47UL << 0) | (1UL << 30) | (3UL << 27);

    TIMER1 -> TEXCON = (1UL << 3) | (1UL << 5) | (2UL << 1);

    NVIC_ClearPendingIRQ(TMR1_IRQn);
    NVIC_EnableIRQ(TMR1_IRQn);
}

void UART1_SendChar(uint8_t c)
{
    while(UART1 -> FSR & (0x01UL << 23));
    UART1 -> THR = c;
}

uint8_t UART1_ReceiveChar()
{
    while(UART1 -> FSR & (0x01UL << 14));
    return (uint8_t)(UART1 -> RBR);
}

void UART1_SendString(const char *str)
{
    while(*str != '\0')
    {
        UART1_SendChar((uint8_t)*str);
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

void PWM0_SetDutyCycle(uint8_t dutyPercent)
{
    if(dutyPercent == 0)
    {
        PWMA -> POE &= ~(0x01UL << 0);
        return;
    }
    if(dutyPercent > 100)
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
    PWM0_SetDutyCycle(90);
    Timer1_Init();
    Uart1_Init();
    while(1)
    {
        if(capture_ready)
        {
            capture_ready = 0U;
            uint32_t periodWidth = captured;
            UART1_SendString("Pulse Width: ");
            UART1_SendUInt32(periodWidth);
            UART1_SendString(" us\r\n");
        }
    }
}