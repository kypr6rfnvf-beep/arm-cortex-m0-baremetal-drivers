#include "NUC100Series.h"
#include "stdbool.h"
#include "moving_average.h"

#define SAMPLE_COUNT 32
#define UART_BYTES_PER_SAMPLE   6U   /* Max ASCII line: "4095\r\n" */
#define UART_TX_BUF_SIZE        (SAMPLE_COUNT * UART_BYTES_PER_SAMPLE)

//volatile forces the frontend to fetch fresh samples from the SRAM
_Alignas(4) static volatile uint16_t adc_buffer[2][SAMPLE_COUNT];
static volatile uint8_t  active_buf   = 0U;
static volatile uint8_t  ready_buf    = 0U;
static volatile bool     data_ready   = false;
static volatile uint32_t dma_overruns = 0U;
static volatile bool     uart_tx_busy = false;

//Here we put the values once and then its not modified
_Alignas(4) static uint8_t uart_tx_buffer[UART_TX_BUF_SIZE];

void SYS_Clock_Init()
{
    //Unlocking the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Enabling the 12 MHz External High Frequency Crystal and wait till clock is stable
    CLK -> PWRCON |= (0x01UL << 0);
    while(!(CLK -> CLKSTATUS & (0x01UL << 0)));

    //Configuring the PLL lock to 48 MHz
    CLK -> PLLCON = CLK_PLLCON_48MHz_HXT;
    while(!(CLK -> CLKSTATUS & (0x01UL << 2)));

    CLK->CLKDIV &= ~(0x0FUL << 0); // Set divider = 1 first
    CLK->CLKSEL0 = (CLK->CLKSEL0 & ~(0x07UL << 0)) | (0x02UL << 0); // Then switch HCLK to PLL

    //Updating the core clock
    SystemCoreClockUpdate();

    //locking the system registers
    SYS -> REGWRPROT = 0x00;
}

void GPIO_Init()
{
    //Unlocking the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Configuring PB.4 (RXD) and P8.5 (TXD) as Alternate function
    SYS -> GPB_MFP |= (0x03UL << 4);
    
    //Confugiguring the ADC.7 (PA.7) as alternate function
    SYS -> GPA_MFP |= (0x01UL << 7);
    SYS -> ALT_MFP &= ~((0x01UL << 11) | (0x01UL << 2));

    //Configuring PC.12 as GPIO pin
    SYS -> GPC_MFP &= ~(0x01UL << 12);

    //Configuring the PWM0 (PA.12) as Alternative function
    SYS -> GPA_MFP |= (0x01UL << 12);

    //locking the system registers
    SYS -> REGWRPROT = 0x00;

    //Configuring PC.12 as Input
    PC -> PMD &= ~(0x03UL << 24);

    // uncomment Following two lines to configure as output
    PC -> PMD |= (0x01UL << 24);
    PC -> DOUT |= (0x01UL << 12);

    //Configuring the PA.7 as Input
    PA -> PMD &= ~(0x03UL << 14);

    //Turning of the digital Path
    PA -> OFFD |= (0x01UL << 23);
}

void PWMA_IRQHandler()
{
    if(PWMA -> PIIR & (0x01UL << 0))
    {
        PWMA -> PIIR = (0x01UL << 0);
        ADC -> ADCR |= (0x01UL << 11); 
    }
}

void PWM0_Init()
{
    // Unlock the system registers
    SYS->REGWRPROT = 0x59;
    SYS->REGWRPROT = 0x16;
    SYS->REGWRPROT = 0x88;

    //Selecting the 48Mhz clock for the PWM0 unit
    CLK -> CLKSEL1 = (CLK -> CLKSEL1 & ~(0x03UL << 28)) | (0x02UL << 28);
    CLK -> APBCLK |= (0x01UL << 20);

    // Lock the system registers
    SYS->REGWRPROT = 0x00;

    // Prescaler = 23 (divides by 24): 48 MHz / 24 = 2 MHz
    PWMA->PPR = (23UL << 0);

    // Clock divider = 1 (CSR = 0x04)
    PWMA->CSR = (0x04UL << 0);

    // Configure Auto-reload (bit 3) BEFORE CNR0/CMR0 & CH0EN
    PWMA->PCR = (0x01UL << 3);

    // Configuring CMR0 and CNR0 value for 1 kHz, 50% duty cycle
    PWMA->CNR0 = 1999UL;
    PWMA->CMR0 = 999UL;

    PWMA -> PIIR = (0x01UL << 0);
    PWMA -> PIER = (0x01UL << 0);

    NVIC_ClearPendingIRQ(PWMA_IRQn);
    NVIC_EnableIRQ(PWMA_IRQn);

    // Enable PWM0 counter (CH0EN) after CNR0/CMR0 are set
    PWMA->PCR |= (0x01UL << 0);

    // Enable PWM0 output pin (PA.12)
    PWMA->POE |= (0x01UL << 0);
}

void PDMA_IRQHandler()
{
    if(PDMA0 -> ISR & (0x01UL << 1))
    {
        PDMA0 -> ISR = 0x01UL << 1;

        if(data_ready)
        {
            dma_overruns ++;
        }

        ready_buf = active_buf;
        active_buf ^= 1U;
        data_ready = true;

        PDMA0 -> DAR = (uint32_t)adc_buffer[active_buf];
        PDMA0 -> BCR = SAMPLE_COUNT * sizeof(uint16_t);
        PDMA0->CSR |= (0x01UL << 23);
    }

    if(PDMA1 -> ISR & (0x01UL << 1))
    {
        PDMA1 -> ISR = (0x01UL << 1);
        uart_tx_busy = false;
    }
}

void PDMA_Init(void)
{
    // Unlock system registers
    SYS->REGWRPROT = 0x59;
    SYS->REGWRPROT = 0x16;
    SYS->REGWRPROT = 0x88;

    // Enable PDMA AHB clock
    CLK->AHBCLK |= (0x01UL << 1);

    // Lock system registers
    SYS->REGWRPROT = 0x00;

    // Enable PDMA Channel 0 (ADC) and Channel 1 (UART1 TX) clocks
    PDMA_GCR->GCRCSR |= (0x03UL << 8);

    // Route ADC_RX -> CH0 and UART1_TX -> CH1
    PDMA_GCR->PDSSR1 = (PDMA_GCR->PDSSR1 & ~((0x0FUL << 24) | (0x0FUL << 12)))
                     | ((0x00UL << 24) | (0x01UL << 12));

    // --- Channel 0: ADC -> SRAM (16-bit, Peripheral-to-Memory) ---
    PDMA0->SAR = (uint32_t)&(ADC->ADPDMA);
    PDMA0->DAR = (uint32_t)adc_buffer[active_buf];
    PDMA0->BCR = SAMPLE_COUNT * sizeof(uint16_t);
    PDMA0->CSR = (0x01UL << 0) | (0x02UL << 4) | (0x00UL << 6) | (0x01UL << 2) | (0x02UL << 19);
    PDMA0->ISR = (0x03UL << 0);   // Clear stale flags
    PDMA0->IER = (0x01UL << 1);   // Enable BLKD_IE

    // --- Channel 1: SRAM -> UART1->THR (8-bit, Memory-to-Peripheral) ---
    PDMA1->SAR = (uint32_t)uart_tx_buffer;
    PDMA1->DAR = (uint32_t)&(UART1->THR);
    PDMA1->CSR = (0x01UL << 0) | (0x00UL << 4) | (0x02UL << 6) | (0x02UL << 2) | (0x01UL << 19);
    PDMA1->ISR = (0x03UL << 0);   // Clear stale flags
    PDMA1->IER = (0x01UL << 1);   // Enable BLKD_IE (do NOT trigger PDMA1 yet!)

    NVIC_ClearPendingIRQ(PDMA_IRQn);
    NVIC_EnableIRQ(PDMA_IRQn);

    // Arm PDMA0 only; PDMA1 is triggered from main() when tx_buffer is ready
    PDMA0->CSR |= (0x01UL << 23);
}

void ADC_Init(void)
{
    // Unlock the system registers
    SYS->REGWRPROT = 0x59;
    SYS->REGWRPROT = 0x16;
    SYS->REGWRPROT = 0x88;

    // Selecting PLL clock for the ADC, step down to 2 MHz ADC clock
    CLK->APBCLK |= (0x01UL << 28);
    CLK->CLKSEL1 = (CLK->CLKSEL1 & ~(0x03UL << 2)) | (0x01UL << 2);
    CLK->CLKDIV = (CLK->CLKDIV & ~(0xFFUL << 16)) | (23UL << 16);

    // Lock the system registers
    SYS->REGWRPROT = 0x00;

    // Enable channel 7
    ADC->ADCHER = (0x01UL << 7);

    // ADEN (bit 0) | ADMD Single-cycle scan (0x02 << 2)
    ADC->ADCR = (0x01UL << 0) | (0x02UL << 2) | (0x01UL << 9);

    // ~20 us+ delay for analog circuitry to stabilize
    for (volatile uint32_t i = 0; i < 1000; i++)
    {

    }
}

uint32_t format_buffer(const volatile uint16_t *val, uint8_t *dst, uint32_t count)
{
    uint32_t bufferCount = 0;

    for (uint32_t i = 0; i < count; i++)
    {
        uint16_t sample = val[i];   // Don't destroy the source buffer
        uint8_t stringData[4];
        uint8_t j = 4;

        if (sample == 0U)
        {
            dst[bufferCount++] = '0';
        }
        else
        {
            while (sample != 0U && j > 0U)
            {
                j--;
                stringData[j] = (uint8_t)('0' + (sample % 10U));
                sample /= 10U;
            }
            for (uint32_t k = j; k < 4U; k++)
            {
                dst[bufferCount++] = stringData[k];
            }
        }

        dst[bufferCount++] = '\r';
        dst[bufferCount++] = '\n';
    }

    return bufferCount;
}

void UART1_Init()
{
    //Unlock the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Select the PLL clock as the UART clock
    CLK -> CLKSEL1 = ( CLK -> CLKSEL1 & ~(0x03UL << 24)) | (0x01UL << 24);
    CLK -> CLKDIV &= ~(0x0FUL << 8);
    CLK -> APBCLK |= (0x01UL << 17);

    //lock the system registers
    SYS -> REGWRPROT = 0x00;

    //Setting the Line control register
    UART1 -> LCR = (0x03UL << 0);

    //Setting the FIFO Control Register
    UART1 -> FCR = (0x03UL << 1);

    //Setting the DMA_TX_ENA (Bit 14)
    UART1 -> IER = (0x01UL << 14);

    //Setting the baud rate
    UART1 -> BAUD = 24UL;
}


int main(void)
{
    SYS_Clock_Init();
    GPIO_Init();
    UART1_Init();// Enable UART1 clock, 115200 8N1, and UART1->IER |= (0x01UL << 14) (DMA_TX_EN)
    PDMA_Init();
    ADC_Init();
    PWM0_Init();

    moving_avg_t mov;
    moving_avg_init(&mov);
    uint16_t output[SAMPLE_COUNT];


    while (1)
    {
        if (data_ready && !uart_tx_busy)
        {
            NVIC_DisableIRQ(PDMA_IRQn);
            uint8_t buf_idx = ready_buf;
            data_ready = false;
            NVIC_EnableIRQ(PDMA_IRQn);

            for(uint32_t i = 0; i < SAMPLE_COUNT ; i++ )
            {
                output[i]=moving_avg_update(&mov,adc_buffer[buf_idx][i]);
            }

            uint32_t tx_len = format_buffer(output, uart_tx_buffer, SAMPLE_COUNT);

            uart_tx_busy = true;
            PDMA1->SAR = (uint32_t)uart_tx_buffer;
            PDMA1->BCR = tx_len;
            PDMA1->CSR |= (0x01UL << 23);
        }
    }
}