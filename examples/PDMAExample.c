#include "NUC100Series.h"

#define SAMPLE_COUNT 32U

_Alignas(4) volatile uint16_t adc_buffer[SAMPLE_COUNT];
volatile uint8_t pdma_done = 0U;

void SYS_Clock_Init()
{
    //unlocking the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Enabling the 12 MHz External High Frequency Crystal and wait till clock is stable.
    CLK -> PWRCON |= (0x01UL << 0);
    while(!(CLK -> CLKSTATUS & (0x01UL << 0)));

    //Configuring the PLL to 48 MHz and wait till clock is stable.
    CLK -> PLLCON = CLK_PLLCON_48MHz_HXT;
    while(!(CLK -> CLKSTATUS & (0x01UL << 2)));

    //Select PLL Clock as Core clock
    CLK -> CLKSEL0 = (CLK -> CLKSEL0 & ~(0x07UL << 0)) | (0x02UL << 0);
    CLK -> CLKDIV &= ~(0x0FUL << 0);

    //update the system clock
    SystemCoreClockUpdate();

    //Locking the system registers
    SYS -> REGWRPROT = 0x00;
}

void GPIO_Init()
{
    //Unlocking the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Configuring the PC.12 as GPIO pin
    SYS -> GPC_MFP &= ~(0x01UL << 12);

    //Configuring the PB.4 (RXD1) and PB.5 (TXD1) as alternate function pin
    SYS -> GPB_MFP = (SYS -> GPB_MFP & ~(0x03UL << 4)) | (0x03UL << 4);

    //Configuring the ADC.7 (PA.7) as alternate function
    SYS -> GPA_MFP |= (0x01UL << 7);
    SYS -> ALT_MFP &= ~((0x01UL << 11) | (0x01UL << 2));

    //locking the system registers
    SYS -> REGWRPROT = 0x00;

    //Configuring the PC.12 as Push pull outputs
    PC -> PMD &= ~(0x03UL << 24);
    PC -> PMD |= (0x01UL << 24);

    //PC.12 is made high
    PC -> DOUT |= (0x01UL << 12);

    //Configuring the PA.7 as input
    PA -> PMD &= ~(0x03UL << 14);
    PA -> OFFD |= (0x01UL << 23);
}

void UART_Init()
{
    //Unlocking the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Select core clock as uart clock
    CLK -> APBCLK |= (0x01UL << 17);
    CLK -> CLKSEL1 = ( CLK -> CLKSEL1 & ~(0x03UL << 24) ) | (0x01UL << 24);

    //setclock divider
    CLK -> CLKDIV &= ~(0x0FUL << 8);

    //locking the system registers
    SYS -> REGWRPROT = 0x00;

    //8 data + 1 stop + 1 start bits
    UART1 -> LCR = (0x03UL << 0);

    //Reset RX and TX FIFO Buffers
    UART1 -> FCR = (0x03UL << 1);

    //Set Baud Rate to 310 UL.
    UART1 -> BAUD = 310UL;
}

void UART1_SendChar(uint8_t c)
{
    //Wait till the fifo buffer is full
    while(UART1 -> FSR & (0x01UL << 23));
    UART1 -> THR = c;
}

void UART1_SendString(uint8_t *str)
{
    while(*str != '\0')
    {
        UART1_SendChar(*str);
        str ++;
    }
}

void ADC_Init()
{
    //Unlock the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    CLK->APBCLK |= (0x01UL << 28); // Enable ADC peripheral clock

    //Selecting the PLL lock as the ADC clock as 2 MHz
    CLK -> CLKSEL1 = (CLK -> CLKSEL1 & ~(0x03UL << 2)) | (0x01UL << 2);
    CLK -> CLKDIV = (CLK -> CLKDIV & ~(0xFFUL << 16)) | (23UL << 16);

    //Lock the system registers
    SYS -> REGWRPROT = 0x00;

    //Selecting the channel ADC.7
    ADC -> ADCHER = (0x01UL << 7);

    /*
    1. Enable the analog circuitry
    2. Continuous mode
    3. enable the PTEN (bit 9)
    */
    ADC -> ADCR = (0x01UL << 0) | (0x03UL << 2) | (0x01UL << 9);

    //20 us delay ...
    for(volatile uint32_t i = 0 ;  i < 1000 ; i++ );

    //to start the conversion
    ADC -> ADCR |= (0x01UL << 11);
}

void PDMA_IRQHandler()
{
    if(PDMA0 -> ISR & (0x01UL << 1))
    {
        PDMA0 -> ISR = (0x01UL << 1);
        pdma_done = 1U;
        ADC -> ADCR &= ~(0x01UL << 11);
    }
}

void PDMA_Init()
{
    //Unlocking the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Enable the Gate clock to enable PDMA
    CLK -> AHBCLK |= (0x01UL << 1);

    //locking the system registers
    SYS -> REGWRPROT = 0x00;

    // Enable PDMA Channel 0 clock (Bit 8 = CLK0_EN)
    PDMA_GCR->GCRCSR |= (0x01UL << 8);

    //Service selection register connecting ADC_RX to PDMA channel 0
    PDMA_GCR ->PDSSR1 &= ~(0x0FUL << 24);

    //Selecting the source register
    PDMA0 -> SAR = (uint32_t)&(ADC -> ADPDMA);

    //Selecting the destination register
    PDMA0 -> DAR = (uint32_t)adc_buffer;

    //Data bytes we need to transfer
    PDMA0 -> BCR = SAMPLE_COUNT * 2;

    PDMA0->CSR = (1UL << 0) | (0x02UL << 4) | (0x00UL << 6) | (0x02UL << 19) | (0x01UL << 2);

    PDMA0 -> IER = (0x01UL << 1);

    NVIC_EnableIRQ(PDMA_IRQn);

    // 9. Trigger PDMA channel start (Bit 23: TRIG_EN)
    PDMA0->CSR |= (1UL << 23);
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

int main()
{
    SYS_Clock_Init();
    GPIO_Init();
    UART_Init();
    PDMA_Init();
    ADC_Init();
    while(1)
    {
        if(pdma_done)
        {
            PC -> DOUT ^= (0x01UL << 12);
            pdma_done = 0U;

            //  Sending the data through the UART line
            for(uint32_t i = 0 ; i < SAMPLE_COUNT ; i++)
            {
                uint16_t val = (adc_buffer[i] & (0xFFFUL << 0));
                UART1_SendUint16(val);
                UART1_SendString((uint8_t *)"\r\n");
            }

            // Re-arm PDMA0 for next 32 samples
            PDMA0->DAR = (uint32_t)adc_buffer;
            PDMA0->BCR = SAMPLE_COUNT * 2U;
            PDMA0->CSR |= (0x01UL << 23);

            ADC->ADSR = (0x01UL << 0);   // Write-1-to-clear ADF before restarting
            ADC->ADCR |= (0x01UL << 11);
        }
    }
}