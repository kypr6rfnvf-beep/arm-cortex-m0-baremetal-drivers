/**
 * @file FilterPDMAExample.c
 * @brief Real-time Q15 FIR and Biquad IIR filtering of ADC7 via PDMA ping-pong.
 *
 * Sampling pipeline:
 *   PWMA CH0 (Center-aligned, 1000 Hz) --HW trigger--> ADC7 (PA.7)
 *     --ADPDMA--> PDMA0 Ping-Pong (2 x 32 samples) --BLKD IRQ--> Main Loop
 *     --> 31-tap Q15 FIR LPF (fc=100 Hz) & 2nd-order Q29/Q30 Biquad IIR LPF (fc=100 Hz)
 *     --> UART1 (PB.5 TXD1, 9600 baud): "raw,fir,iir\r\n"
 *
 * Build:
 *   make EXAMPLE=FilterPDMAExample EXTRA_SRCS="drivers/fir_filter.c drivers/iir_filter.c"
 */

#include "NUC100Series.h"
#include "dsp_q15.h"
#include "fir_filter.h"
#include "iir_filter.h"
#include "filter_coeffs.h"
#include <stdbool.h>
#include <stdint.h>

#define SAMPLE_COUNT 32U

_Alignas(4) static volatile uint16_t adc_buffer[2][SAMPLE_COUNT];
static volatile uint8_t  active_buf   = 0U;
static volatile uint8_t  ready_buf    = 0U;
static volatile bool     data_ready   = false;
static volatile uint32_t dma_overruns = 0U;

static int16_t            fir_state[FIR_LPF_100HZ_FS1000_TAPS];
static fir_q15_t          fir_lpf;

static iir_biquad_state_t iir_states[IIR_BUTTER2_100HZ_FS1000_STAGES];
static iir_biquad_q15_t   iir_lpf;

static void SYS_Clock_Init(void)
{
    SYS->REGWRPROT = 0x59;
    SYS->REGWRPROT = 0x16;
    SYS->REGWRPROT = 0x88;

    /* Enable 12 MHz HXT and wait until stable */
    CLK->PWRCON |= (0x01UL << 0);
    while (!(CLK->CLKSTATUS & (0x01UL << 0)));

    /* Configure PLL to 48 MHz and wait until stable */
    CLK->PLLCON = CLK_PLLCON_48MHz_HXT;
    while (!(CLK->CLKSTATUS & (0x01UL << 2)));

    /* Select PLL as HCLK with divider = 1 */
    CLK->CLKSEL0 = (CLK->CLKSEL0 & ~(0x07UL << 0)) | (0x02UL << 0);
    CLK->CLKDIV &= ~(0x0FUL << 0);

    SystemCoreClockUpdate();
    SYS->REGWRPROT = 0x00;
}

static void GPIO_Init(void)
{
    SYS->REGWRPROT = 0x59;
    SYS->REGWRPROT = 0x16;
    SYS->REGWRPROT = 0x88;

    /* PC.12 as GPIO LED output */
    SYS->GPC_MFP &= ~(0x01UL << 12);

    /* PB.4 (RXD1) and PB.5 (TXD1) */
    SYS->GPB_MFP = (SYS->GPB_MFP & ~(0x03UL << 4)) | (0x03UL << 4);

    /* PA.7 as ADC7 analog input */
    SYS->GPA_MFP |= (0x01UL << 7);
    SYS->ALT_MFP &= ~((0x01UL << 11) | (0x01UL << 2));

    SYS->REGWRPROT = 0x00;

    PC->PMD &= ~(0x03UL << 24);
    PC->PMD |= (0x01UL << 24);
    PC->DOUT |= (0x01UL << 12);

    /* Disable PA.7 digital input path to prevent leakage */
    PA->PMD &= ~(0x03UL << 14);
    PA->OFFD |= (0x01UL << 23);
}

static void UART1_Init(void)
{
    SYS->REGWRPROT = 0x59;
    SYS->REGWRPROT = 0x16;
    SYS->REGWRPROT = 0x88;

    CLK->APBCLK |= (0x01UL << 17);
    CLK->CLKSEL1 = (CLK->CLKSEL1 & ~(0x03UL << 24)) | (0x01UL << 24);
    CLK->CLKDIV &= ~(0x0FUL << 8);

    SYS->REGWRPROT = 0x00;

    /* 8N1, reset FIFOs, 9600 baud @ 48 MHz */
    UART1->LCR  = (0x03UL << 0);
    UART1->FCR  = (0x03UL << 1);
    UART1->BAUD = 310UL;
}

static void UART1_SendChar(uint8_t c)
{
    while (UART1->FSR & (0x01UL << 23));
    UART1->THR = c;
}

static void UART1_SendString(const char *str)
{
    while (*str != '\0')
    {
        UART1_SendChar((uint8_t)*str);
        str++;
    }
}

static void UART1_SendUint16(uint16_t value)
{
    if (value == 0U)
    {
        UART1_SendChar((uint8_t)'0');
        return;
    }

    char buffer[6];
    uint8_t i = 5U;
    buffer[i] = '\0';

    while (value != 0U)
    {
        i--;
        buffer[i] = (char)('0' + (value % 10U));
        value /= 10U;
    }
    UART1_SendString(&buffer[i]);
}

void PDMA_IRQHandler(void)
{
    uint32_t status = PDMA0->ISR;

    if (status & PDMA_ISR_BLKD_IF_Msk)
    {
        /* Write-1-to-clear block transfer done flag */
        PDMA0->ISR = PDMA_ISR_BLKD_IF_Msk;

        if (data_ready)
        {
            dma_overruns++;
        }

        ready_buf   = active_buf;
        active_buf ^= 1U;
        data_ready  = true;

        /* Re-arm PDMA channel 0 for the alternate ping-pong buffer */
        PDMA0->DAR  = (uint32_t)adc_buffer[active_buf];
        PDMA0->BCR  = SAMPLE_COUNT * sizeof(uint16_t);
        PDMA0->CSR |= PDMA_CSR_TRIG_EN_Msk;
    }
}

static void PDMA_Init(void)
{
    SYS->REGWRPROT = 0x59;
    SYS->REGWRPROT = 0x16;
    SYS->REGWRPROT = 0x88;

    CLK->AHBCLK |= (0x01UL << 1);

    SYS->REGWRPROT = 0x00;

    /* Enable PDMA Channel 0 clock and route ADC_RX to Channel 0 */
    PDMA_GCR->GCRCSR |= (0x01UL << 8);
    PDMA_GCR->PDSSR1 &= ~(0x0FUL << 24);

    PDMA0->SAR = (uint32_t)&(ADC->ADPDMA);
    PDMA0->DAR = (uint32_t)adc_buffer[0];
    PDMA0->BCR = SAMPLE_COUNT * sizeof(uint16_t);

    /* PDMACEN | SAD=Fixed | DAD=Inc | 16-bit APB transfer | Peripheral-to-Memory */
    PDMA0->CSR = (1UL << 0) | (0x02UL << 4) | (0x00UL << 6) | (0x02UL << 19) | (0x01UL << 2);
    PDMA0->IER = PDMA_IER_BLKD_IE_Msk;

    NVIC_EnableIRQ(PDMA_IRQn);
    PDMA0->CSR |= PDMA_CSR_TRIG_EN_Msk;
}

static void ADC_Init(void)
{
    SYS->REGWRPROT = 0x59;
    SYS->REGWRPROT = 0x16;
    SYS->REGWRPROT = 0x88;

    CLK->APBCLK |= (0x01UL << 28);
    /* ADC clock = PLL (48 MHz) / 24 = 2 MHz */
    CLK->CLKSEL1 = (CLK->CLKSEL1 & ~(0x03UL << 2)) | (0x01UL << 2);
    CLK->CLKDIV  = (CLK->CLKDIV & ~(0xFFUL << 16)) | (23UL << 16);

    SYS->REGWRPROT = 0x00;

    ADC->ADCHER = (0x01UL << 7);

    /* Single-cycle scan mode, PWM hardware trigger, PDMA transfer enabled (ADIE=0) */
    ADC->ADCR = ADC_ADCR_TRGS_PWM
              | ADC_ADCR_TRGEN_ENABLE
              | ADC_ADCR_ADMD_SINGLE_CYCLE
              | ADC_ADCR_PTEN_Msk
              | ADC_ADCR_ADEN_CONVERTER_ENABLE;
    ADC->ADSR = ADC_ADSR_ADF_Msk;

    /* ~20 us stabilization delay for internal analog reference */
    for (volatile uint32_t i = 0; i < 1000U; i++);
}

static void PWM0_ADCTrigger_Init(void)
{
    SYS->REGWRPROT = 0x59;
    SYS->REGWRPROT = 0x16;
    SYS->REGWRPROT = 0x88;

    CLK->APBCLK |= CLK_APBCLK_PWM01_EN_Msk;
    /* PWM01 clock = HCLK (48 MHz) */
    CLK->CLKSEL1 = (CLK->CLKSEL1 & ~CLK_CLKSEL1_PWM01_S_Msk) | (0x02UL << CLK_CLKSEL1_PWM01_S_Pos);
    CLK->CLKSEL2 &= ~CLK_CLKSEL2_PWM01_S_E_Msk;

    SYS->REGWRPROT = 0x00;

    /* Center-aligned + auto-reload mode must be configured before CNR0/CMR0 */
    PWMA->PCR = PWM_PCR_PWM01TYPE_Msk | PWM_PCR_CH0MOD_Msk;

    /* PWM0 clock = 48 MHz / ((23 + 1) * 1) = 2 MHz */
    PWMA->PPR = (PWMA->PPR & ~PWM_PPR_CP01_Msk) | (23UL << PWM_PPR_CP01_Pos);
    PWMA->CSR = (PWMA->CSR & ~PWM_CSR_CSR0_Msk) | (4UL << PWM_CSR_CSR0_Pos);

    /* Center-aligned period = 2 * (999 + 1) = 2000 ticks -> 2 MHz / 2000 = 1000 Hz */
    PWMA->CNR0 = 999UL;
    PWMA->CMR0 = 499UL;

    /* Enable PWM0 center-aligned trigger to ADC (no GPIO pin output needed) */
    PWMA->TCON |= PWM_TCON_PWM0TEN_Msk;
    PWMA->PCR  |= PWM_PCR_CH0EN_Msk;
}

int main(void)
{
    int16_t q15_in[SAMPLE_COUNT];
    int16_t q15_fir[SAMPLE_COUNT];
    int16_t q15_iir[SAMPLE_COUNT];

    SYS_Clock_Init();
    GPIO_Init();
    UART1_Init();

    fir_q15_init(&fir_lpf,
                 fir_lpf_100hz_fs1000_coeffs,
                 fir_state,
                 FIR_LPF_100HZ_FS1000_TAPS);

    iir_biquad_q15_init(&iir_lpf,
                        iir_butter2_lpf_100hz_fs1000,
                        iir_states,
                        IIR_BUTTER2_100HZ_FS1000_STAGES);

    PDMA_Init();
    ADC_Init();
    PWM0_ADCTrigger_Init();

    while (1)
    {
        if (data_ready)
        {
            uint8_t buf_idx = ready_buf;
            data_ready = false;

            PC->DOUT ^= (0x01UL << 12);

            for (uint32_t i = 0U; i < SAMPLE_COUNT; i++)
            {
                q15_in[i] = dsp_adc12_to_q15_unipolar(adc_buffer[buf_idx][i]);
            }

            fir_q15_process_block(&fir_lpf, q15_in, q15_fir, SAMPLE_COUNT);
            iir_biquad_q15_process_block(&iir_lpf, q15_in, q15_iir, SAMPLE_COUNT);

            /* Stream the latest sample from this 32 ms block: raw,fir,iir */
            uint16_t raw_out = adc_buffer[buf_idx][SAMPLE_COUNT - 1U] & 0x0FFFU;
            uint16_t fir_out = dsp_q15_to_adc12_unipolar(q15_fir[SAMPLE_COUNT - 1U]);
            uint16_t iir_out = dsp_q15_to_adc12_unipolar(q15_iir[SAMPLE_COUNT - 1U]);

            UART1_SendUint16(raw_out);
            UART1_SendChar((uint8_t)',');
            UART1_SendUint16(fir_out);
            UART1_SendChar((uint8_t)',');
            UART1_SendUint16(iir_out);
            UART1_SendString("\r\n");
        }
    }
}
