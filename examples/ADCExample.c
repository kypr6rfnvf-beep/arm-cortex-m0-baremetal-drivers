#include "NUC100Series.h"

void SYS_Clock_Init()
{
    //Unlocking the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Enable the 12 MHz High Frequency External Crystal
    CLK -> PWRCON |= (0x01UL << 0);
    while(!(CLK -> CLKSTATUS & (0x01UL << 0)));

    //Configuring the clock to 48 MHz
    CLK -> PLLCON = CLK_PLLCON_48MHz_HXT;
    while(!(CLK -> CLKSTATUS & (0x01UL << 2)));

    CLK -> CLKSEL0 = (CLK -> CLKSEL0 & ~(0x07UL << 0)) | (0x02UL << 0);
    CLK -> CLKDIV &= ~(0x0FUL << 0);

    //locking the system registers
    SYS -> REGWRPROT = 0x00;
}

void GPIO_Init()
{
    //Unlock the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Configuring the PA.7 (ADC7) as Alternate function
    SYS -> GPA_MFP |= (0x01UL << 7);
    SYS -> ALT_MFP &= ~((0x01UL << 11) | (0x01UL << 2));

    //Configuring the PC.12 as GPIO pin
    SYS -> GPC_MFP &= ~(0x01UL << 12);

    //Configuring the PB.4 (RXD1) and PB.5 (TXD1) pin as Alternate function pin
    SYS -> GPB_MFP &= ~(0x03UL << 4);
    SYS -> GPB_MFP |= (0x03UL << 4);

    //locking the system registers
    SYS -> REGWRPROT = 0x00;

    PA -> PMD &= ~(0x03UL << 14);
    PA -> OFFD |= (0x01UL << 23);

    //Configuring the PC.12 as outputs
    PC -> PMD &= ~(0x03UL << 24);
    PC -> PMD |= (0x01UL << 24);
    PC -> DOUT &= ~(0x01UL << 12);
}

void UART1_Init()
{
    //Unlocking the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Selecting the PLL clock for the uart
    CLK -> APBCLK |= (0x01UL << 17);
    CLK -> CLKSEL1 = (CLK -> CLKSEL1 & ~(0x03UL << 24)) | (0x01UL << 24);

    //Configuring the line control register
    UART1 -> LCR = (0x03UL << 0);

    //Configfuring the fifo control register
    UART1 -> FCR = (0x03UL << 1);

    //Configuring the baud Rate
    UART1 -> BAUD = 310UL;

    //locking the system registers
    SYS -> REGWRPROT = 0x00;
}

void UART1_SendChar(uint8_t ch)
{
    while(UART1 -> FSR & (0x01UL << 23));
    UART1 -> THR = ch;
}

void UART1_SendString(const uint8_t *str)
{
    while(*str !='\0')
    {
        UART1_SendChar(*str);
        str ++;
    }
}

void ADC0_Init()
{
    //Unlock the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    CLK -> APBCLK |= (0x01UL << 28);

    //Selecting the PLL clock and dividing the clock to generate 2MHz
    CLK -> CLKSEL1 = (CLK -> CLKSEL1 & ~(0x03UL << 2)) | (0x02UL << 2);
    CLK -> CLKDIV = (CLK -> CLKDIV & ~(0xFFUL << 16)) | (23UL << 16);

    //locking the system registers
    SYS -> REGWRPROT = 0x00;

    //Enable ADC analog circuitry , single mode and single ended
    ADC -> ADCR = (0x01UL << 0);

    //Clearing the flag by write to clear
    ADC -> ADSR = (0x01UL << 0);

    //selecting ADC.7
    ADC -> ADCHER = (0x01UL << 7);

    // Small stabilization delay (~20 us) for internal analog reference
    for (volatile uint32_t i = 0; i < 1000; i++);
}

uint16_t ADC_Read()
{
    //Write to clear the Conversion Flag
    ADC -> ADSR = (0x01UL << 0);

    //Starting the conversion
    ADC -> ADCR |= (0x01UL << 11);

    //Waiting till the Conversion to complete
    while(!(ADC -> ADSR & (0x01UL << 0)));

    //Write to clear the Conversion Flag
    ADC -> ADSR = (0x01UL << 0);

    return (uint16_t)(ADC -> ADDR[7] & (0xFFFUL));
}

void UART1_SendUint16(uint16_t value)
{
    if(value == 0)
    {
        UART1_SendChar((uint8_t)'0');
        return;
    }
    uint8_t buffer[11];
    uint8_t i = 10;
    buffer[i] = '\0';

    while(value != 0U)
    {
        i--;
        buffer[i] = (uint8_t)('0' + (value % 10UL));
        value = value / 10UL;
    }
    UART1_SendString(&buffer[i]);
}


int main(void)
{
    SYS_Clock_Init();
    GPIO_Init();
    UART1_Init();
    ADC0_Init();

    while (1)
    {
        uint16_t value = ADC_Read();
        UART1_SendUint16(value);
        UART1_SendString((const uint8_t *)"\r\n");

        PC->DOUT ^= (0x01UL << 12);
        for (volatile uint32_t d = 0; d < 200000; d++);
    }
}