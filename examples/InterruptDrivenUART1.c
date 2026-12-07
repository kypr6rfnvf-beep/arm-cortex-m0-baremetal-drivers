#include "NUC100Series.h"
#include <stdbool.h>

#define TXBUFSIZE 512U
#define TXBUFMASK (TXBUFSIZE - 1U)

static volatile uint8_t txBuffer[TXBUFSIZE];
static volatile uint32_t txReadIndex = 0U;
static volatile uint32_t txWriteIndex = 0U;

#define RXBUFSIZE 512U
#define RXBUFMASK (RXBUFSIZE - 1U)

static volatile uint8_t rxBuffer[RXBUFSIZE];
static volatile uint32_t rxReadIndex = 0U;
static volatile uint32_t rxWriteIndex = 0U;

void SYS_Clock_Init(void)
{
    SYS->REGWRPROT = 0x59;
    SYS->REGWRPROT = 0x16;
    SYS->REGWRPROT = 0x88;

    CLK->PWRCON |= (0x01UL << 0);
    while (!(CLK->CLKSTATUS & (0x01UL << 0)));

    CLK->PLLCON = CLK_PLLCON_48MHz_HXT;
    while (!(CLK->CLKSTATUS & (0x01UL << 2)));

    CLK->CLKSEL0 = (CLK->CLKSEL0 & ~(0x07UL << 0)) | (0x02UL << 0);
    CLK->CLKDIV &= ~(0x0FUL << 0);

    SystemCoreClockUpdate();

    SYS->REGWRPROT = 0x00;
}

void UART1_IRQHandler(void)
{
    // RX: RDA_INT (bit 8) or TOUT_INT (bit 12)
    if (UART1->ISR & ((0x01UL << 8) | (0x01UL << 12)))
    {
        while (!(UART1->FSR & (0x01UL << 14)))
        {
            uint8_t receivedByte = (uint8_t)(UART1->RBR & 0xFFUL);
            uint32_t nextWrite = (rxWriteIndex + 1UL) & RXBUFMASK;

            if (nextWrite != rxReadIndex)
            {
                rxBuffer[rxWriteIndex] = receivedByte;
                rxWriteIndex = nextWrite;
            }
        }
    }

    // TX: THRE_INT (bit 9)
    if (UART1->ISR & (0x01UL << 9))
    {
        while ((txReadIndex != txWriteIndex) && !(UART1->FSR & (0x01UL << 23)))
        {
            UART1->THR = txBuffer[txReadIndex];
            txReadIndex = (txReadIndex + 1UL) & TXBUFMASK;
        }
        if (txReadIndex == txWriteIndex)
        {
            UART1->IER &= ~(0x01UL << 1);
        }
    }
}

void GPIO_Init(void)
{
    SYS->REGWRPROT = 0x59;
    SYS->REGWRPROT = 0x16;
    SYS->REGWRPROT = 0x88;

    SYS->GPB_MFP |= (0x03UL << 4);
    SYS->GPC_MFP &= ~(0x01UL << 12);

    SYS->REGWRPROT = 0x00;

    // PB.4 (RXD1) = Input (00), PB.5 (TXD1) = Push-Pull Output (01)
    PB->PMD = (PB->PMD & ~(0x0FUL << 8)) | (0x04UL << 8);

    // PC.12 (LED) = Push-Pull Output (01), initially high (off)
    PC->PMD = (PC->PMD & ~(0x03UL << 24)) | (0x01UL << 24);
    PC->DOUT |= (0x01UL << 12);
}

void UART1_Init(void)
{
    SYS->REGWRPROT = 0x59;
    SYS->REGWRPROT = 0x16;
    SYS->REGWRPROT = 0x88;

    CLK->APBCLK |= (0x01UL << 17);
    CLK->CLKSEL1 = (CLK->CLKSEL1 & ~(0x03UL << 24)) | (0x01UL << 24);
    CLK->CLKDIV &= ~(0x0FUL << 8);

    UART1->LCR = 0x03UL;
    UART1->FCR = (0x03UL << 1);
    UART1->BAUD = 310;
    UART1->TOR = 40;

    UART1->IER = (0x01UL << 0) | (0x01UL << 4) | (0x01UL << 11);
    NVIC_ClearPendingIRQ(UART1_IRQn);
    NVIC_EnableIRQ(UART1_IRQn);

    SYS->REGWRPROT = 0x00;
}

bool UART1_ReadByte(uint8_t *ch)
{
    if (rxReadIndex == rxWriteIndex) return false;
    *ch = rxBuffer[rxReadIndex];
    rxReadIndex = (rxReadIndex + 1UL) & RXBUFMASK;
    return true;
}

bool UART1_SendChar(uint8_t ch)
{
    uint32_t nextTxWriteIndex = (txWriteIndex + 1UL) & TXBUFMASK;
    if (nextTxWriteIndex == txReadIndex) return false;

    txBuffer[txWriteIndex] = ch;
    txWriteIndex = nextTxWriteIndex;

    UART1->IER |= (0x01UL << 1);
    return true;
}

void UART1_SendString(const char *str)
{
    while (*str != '\0')
    {
        while (!UART1_SendChar((uint8_t)*str));
        str++;
    }
}

int main(void)
{
    SYS_Clock_Init();
    GPIO_Init();
    UART1_Init();

    UART1_SendString("UART1 Echo Ready\r\n");

    uint8_t ch;
    while (1)
    {
        while (UART1_ReadByte(&ch))
        {
            PC->DOUT ^= (0x01UL << 12); // Toggle LED on received byte
            while (!UART1_SendChar(ch));
        }
    }
}