#include "NUC100Series.h"
#include "system_NUC100Series.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t  reg;
    uint16_t val;
} codec_reg_val_t;

void SYS_Clock_Init()
{
    //Unlock the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Enable 12MHz High Frequency External Crystal , wait till clock stable
    CLK -> PWRCON |= (0x01UL << 0);
    while(!(CLK -> CLKSTATUS & (0x01UL << 0)));

    //Configure PLL to generate 48 MHz clock
    CLK -> PLLCON = CLK_PLLCON_48MHz_HXT;
    while(!(CLK -> CLKSTATUS & (0x01UL << 2)));

    //Select PLL clock as System Clock
    CLK -> CLKSEL0 = (CLK -> CLKSEL0 & ~(0x07UL << 0)) | (0x02UL << 0);

    //update the system core clock
    SystemCoreClockUpdate();

    SYS -> REGWRPROT = 0x00UL;
}

void UART1_Init()
{
    //Unlock the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Enable Gate Clock for the UART Pheripheral
    CLK -> APBCLK |= (0x01UL << 17);

    //Select PLL as UART Clock Source
    CLK -> CLKSEL1 = (CLK -> CLKSEL1 & ~(0x03UL << 24)) | (0x01UL << 24);

    //Configure PB.4 and PB.5 as Alternate Function Pin
    SYS -> GPB_MFP = (SYS -> GPB_MFP & ~(0x03UL << 4)) | (0x03UL << 4);

    //Set clock div as 0
    CLK -> CLKDIV &= ~(0x0FUL << 8);

    //Lock system registers
    SYS -> REGWRPROT = 0x00;

    //Set up Line Control Registers 1 start | 8 Data bits | 1 stop bits
    UART1 -> LCR = (0x03UL << 0);

    //Reset TX and RX FIFO BUffer
    UART1 -> FCR = (0x03UL << 1);

    //Set Baud Rate to 115200
    UART1 -> BAUD = 24UL;
}

//UART Helper To send Data
void UART1_SendChar(uint8_t ch)
{
    //Wait till TX Buffer is Free
    while(UART1 -> FSR & (0x01UL << 23));
    UART1 -> THR = ch;
}

void UART1_SendString(const char *str)
{
    while(*str != '\0')
    {
        UART1_SendChar((uint8_t)*str);
        str ++;
    }
}

void GPIO_Init()
{
    //Unlock system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Configure as GPIO Pin
    SYS -> GPC_MFP &= ~(0x01UL << 12);

    //Configure as Push Pull Output
    PC -> PMD = ( PC -> PMD & ~(0x03UL << 24) ) | (0x01UL << 24);

    //Set PC.12 pin High
    PC -> DOUT |= (0x01UL << 12);

    //lock system registers
    SYS -> REGWRPROT = 0x00;
}

void I2C0_Init()
{
    //Unlock system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //I2C clock source is Core clock

    //Configure Gate Clock for I2C Pheripheral
    CLK -> APBCLK |= (0x01UL << 8);

    //Configure PA.8 (I2C0SDA) and PA.9 (I2C0SCL) as Alternate Function Pin
    SYS -> GPA_MFP = (SYS -> GPA_MFP & ~(0x03UL << 8)) | (0x03UL << 8);

    //lock system registers
    SYS -> REGWRPROT = 0x00;

    //Set I2C clock to 100 Kbps
    I2C0 -> I2CLK = 119UL;

    //Enable I2C Controller
    I2C0 -> I2CON = (0x01UL << 6);
}

// Executes one I2C0 state-machine step and checks the resulting bus status.
bool I2C0_Step(uint32_t ctrl_flags, uint32_t expected_status)
{
    // Bit 6 (ENSI): Enable I2C interface.
    // Bit 3 (SI):   Write 1 to clear the interrupt flag and trigger the next step.
    // ctrl_flags:   Step-specific control bits (e.g., STA, STO, AA).
    I2C0->I2CON = (0x01UL << 6) | (0x01UL << 3) | ctrl_flags;

    // Poll SI (bit 3) until hardware completes the bus event and raises it again.
    while (!(I2C0->I2CON & (0x01UL << 3)));

    // Confirm the I2C bus transitioned to the expected status code.
    return (I2C0->I2CSTATUS == expected_status);
}

bool I2C0_Stop()
{
    // Bit 6 (ENSI): Enable I2C interface.
    // Bit 3 (SI):   Write 1 to clear the interrupt flag and trigger the next step.
    // Bit 4 (STO):  Transmit STO control Bits
    I2C0 -> I2CON = (0x01UL << 6) | (0x01UL << 3) | (0x01UL << 4);

    // Wait till Stop bit is cleared By Hardware
    while(I2C0 -> I2CON & (0x01UL << 4));

    return 0;
}

//To write to codec probe
uint8_t codec_probe()
{
    //Send start condition
    if(!(I2C0_Step((0x01UL << 5), (0x08UL << 0) ))) return I2C0_Stop();

    //Send SLave Address (0x1A) + W (0x1A << 1) -> (0x34)
    I2C0 -> I2CDAT = 0x34UL;
    if(!(I2C0_Step((0x00UL << 0) , (0x18UL << 0) ))) return I2C0_Stop();

    //Send Stop Command
    I2C0_Stop();

    return 1U;
}

uint8_t Codec_WriteReg( uint8_t reg , uint16_t value )
{
    //Send Start Condition
    if(!(I2C0_Step((0x01UL << 5) , (0x08UL << 0) ))) return I2C0_Stop();

    //Send Slave Address + Mode (0x1A) + W (0x1A << 1) -> (0x34)
    I2C0 -> I2CDAT = 0x34UL;
    if(!(I2C0_Step((0x00UL << 0) , (0x18UL << 0) ))) return I2C0_Stop();

    //Send Data byte
    I2C0 -> I2CDAT = ((reg & 0x7F) << 1) | ((value >> 8) & 1);
    if(!(I2C0_Step((0x00UL << 0) , (0x28UL << 0) ))) return I2C0_Stop();

    I2C0 -> I2CDAT = (value & 0xFF);
    if(!(I2C0_Step((0x00UL << 0) , (0x28UL << 0) ))) return I2C0_Stop();

    //Send Stop Command
    I2C0_Stop();
    return 1;
}

void I2S_Init(void)
{
    // Unlock protected system/clock registers
    SYS->REGWRPROT = 0x59;
    SYS->REGWRPROT = 0x16;
    SYS->REGWRPROT = 0x88;

    // Enable APB gate clock for the I2S peripheral (APBCLK[29] = I2S_EN)
    CLK->APBCLK |= (0x01UL << 29);

    // Select 12 MHz external crystal (HXT) as I2S clock source (CLKSEL2[1:0] = 00)
    CLK->CLKSEL2 &= ~(0x03UL << 0);

    // Route PA.15 to I2S_MCLK: (ALT_MFP1[12], ALT_MFP[9], GPA_MFP[15]) = (0, 1, 1)
    SYS->GPA_MFP  |= (0x01UL << 15);
    SYS->ALT_MFP  |= (0x01UL << 9);
    SYS->ALT_MFP1 &= ~(0x01UL << 12);

    // Route PC.0..PC.3 to I2S_LRCLK, BCLK, DI, DO: GPC_MFP[3:0] = 1, ALT_MFP[8:5] = 1
    SYS->GPC_MFP |= (0x0FUL << 0);
    SYS->ALT_MFP |= (0x0FUL << 5);

    // Lock protected registers
    SYS->REGWRPROT = 0x00;

    // MCLK_DIV = 0 -> F_MCLK = F_I2SCLK = 12 MHz (drives codec PLL on PA.15)
    I2S->CLKDIV = 0UL;

    // Configure I2S controller (stereo, standard I2S format, RX/TX still disabled):
    //   [15]   MCLKEN    = 1  (output 12 MHz MCLK on PA.15)
    //   [8]    SLAVE     = 1  (codec PLL generates BCLK & LRCLK)
    //   [5:4]  WORDWIDTH = 01 (16-bit signed PCM samples)
    //   [0]    I2SEN     = 1  (enable I2S controller so MCLK starts immediately)
    I2S->CON = (0x01UL << 15) | (0x01UL << 8) | (0x01UL << 4) | (0x01UL << 0);
}

uint8_t Codec_Init_Input(bool use_mic)
{
    // 1. Software reset and ~10 ms settle time (48 MHz clock)
    if (!Codec_WriteReg(0x00U, 0x000U)) return 0U;
    for (volatile uint32_t i = 0; i < 120000UL; i++) {}

    // 2. Configure PLL and power up core blocks first
    static const codec_reg_val_t pll_pwr_cfg[] = {
        { 0x24U, 0x008U }, // R36: PLL N = 8
        { 0x25U, 0x00CU }, // R37: PLL K1
        { 0x26U, 0x093U }, // R38: PLL K2
        { 0x27U, 0x0E9U }, // R39: PLL K3 (ratio = 8.192 -> 24.576 MHz)
        { 0x01U, 0x0FFU }, // R1:  Power up PLL, MICBIAS (bit 4 fixed), bias, I/O, AUX
        { 0x02U, 0x03FU }, // R2:  Power up L/R ADC, L/R PGA, L/R Boost
    };

    for (uint32_t i = 0; i < (sizeof(pll_pwr_cfg) / sizeof(pll_pwr_cfg[0])); i++) {
        if (!Codec_WriteReg(pll_pwr_cfg[i].reg, pll_pwr_cfg[i].val)) return 0U;
    }

    // Allow PLL and internal bias to settle (~10 ms at 48 MHz)
    for (volatile uint32_t i = 0; i < 120000UL; i++) {}

    // 3. I2S format, clocking (master), filters, and ADC volume
    static const codec_reg_val_t core_cfg[] = {
        { 0x04U, 0x010U }, // R4:  16-bit, stereo, standard I2S format
        { 0x05U, 0x000U }, // R5:  Normal operation (no loopback/companding)
        { 0x06U, 0x1ADU }, // R6:  PLL clock / 6 (16 kHz), codec is BCLK/LRCLK Master
        { 0x07U, 0x006U }, // R7:  16 kHz internal filter preset
        { 0x0EU, 0x108U }, // R14: ADC 128x oversampling + DC high-pass filter ON
        { 0x0FU, 0x0FFU }, // R15: Left ADC digital volume = 0 dB
        { 0x10U, 0x1FFU }, // R16: Right ADC digital volume = 0 dB (bit 8 latches L+R)
    };

    for (uint32_t i = 0; i < (sizeof(core_cfg) / sizeof(core_cfg[0])); i++) {
        if (!Codec_WriteReg(core_cfg[i].reg, core_cfg[i].val)) return 0U;
    }

    // 4. Input routing: Onboard MIC (true) vs 3.5 mm AUX-IN (false)
    static const codec_reg_val_t mic_cfg[] = {
        { 0x2CU, 0x033U }, // R44: Connect L/R MIC P and N pins -> PGA (fixed from 0x011U)
        { 0x2DU, 0x028U }, // R45: Left PGA = +35.25 dB, unmuted
        { 0x2EU, 0x128U }, // R46: Right PGA = +35.25 dB (latch L+R)
        { 0x2FU, 0x100U }, // R47: Left +20 dB mic boost
        { 0x30U, 0x100U }, // R48: Right +20 dB mic boost
    };

    static const codec_reg_val_t aux_cfg[] = {
        { 0x2CU, 0x000U }, // R44: Disconnect MIC/LINE from PGA
        { 0x2DU, 0x090U }, // R45: Left PGA zero-cross + 0 dB
        { 0x2EU, 0x190U }, // R46: Right PGA zero-cross + 0 dB (latch L+R)
        { 0x2FU, 0x005U }, // R47: LAUXIN -> Left boost at 0 dB
        { 0x30U, 0x005U }, // R48: RAUXIN -> Right boost at 0 dB
    };

    const codec_reg_val_t *in_cfg = use_mic ? mic_cfg : aux_cfg;
    for (uint32_t i = 0; i < 5U; i++) {
        if (!Codec_WriteReg(in_cfg[i].reg, in_cfg[i].val)) return 0U;
    }

    return 1U;
}
int16_t codec_capture(void)
{
    while (I2S->STATUS & (0x01UL << 12)); // Wait while RXEMPTY (bit 12) is 1
    return (int16_t)(I2S->RXFIFO & 0xFFFFUL);
}

void codec_capture_block(int16_t *buf, uint32_t count)
{
    if (!buf) return;

    // Pulse CLR_RXFIFO so it doesn't stay latched
    I2S->CON |= (0x01UL << 19);
    I2S->CON &= ~(0x01UL << 19);

    for (uint32_t i = 0; i < count; )
    {
        while (I2S->STATUS & (0x01UL << 12)); // Wait while RXEMPTY (bit 12) is 1
        uint32_t word = I2S->RXFIFO;

        buf[i++] = (int16_t)(word & 0xFFFFUL);          // Lower 16 bits
        if (i < count) {
            buf[i++] = (int16_t)((word >> 16) & 0xFFFFUL); // Upper 16 bits
        }
    }
}

void UART1_SendInt16(uint16_t val)
{
    char buf[8];
    int i = 7;
    buf[i] = '\0';

    if (val == 0)
    {
        UART1_SendChar('0');
        return;
    }

   uint32_t mag = val;

    while (mag != 0UL)
    {
        i--;
        buf[i] = (char)('0' + (mag % 10UL));
        mag /= 10UL;
    }

    UART1_SendString(&buf[i]);
}

int main()
{
    int16_t buf[128U];
    SYS_Clock_Init();
    UART1_Init();
    GPIO_Init();
    I2C0_Init();
    I2S_Init();
    if (!Codec_Init_Input(true)) {
    UART1_SendString("Codec Init FAILED!\r\n");
}

    UART1_SendString("NUC140 Ready \r\n");
    // Flush RX FIFO and enable I2S RX
    I2S->CON |= (0x01UL << 19); // CLR_RXFIFO
    I2S->CON |= (0x01UL << 2);  // RXEN

    // Wait with timeout until RXEMPTY (bit 12) clears -> proves BCLK/LRCLK/DI are active
    uint32_t timeout = 500000UL;
    while ((I2S->STATUS & (0x01UL << 12)) && (timeout > 0UL)) {
        timeout--;
    }
    if (timeout > 0UL) {
        UART1_SendString("I2S RX Active!\r\n");
    } else {
        UART1_SendString("I2S RX Timeout (no BCLK/LRCLK)\r\n");
    }
    while(1)
    {
        codec_capture_block(buf , 128U);
        PC -> DOUT ^= (0x01UL << 12);
        for(uint32_t i = 0; i < 128U ; i++ )
        {
            uint16_t sample_12bit = (uint16_t)(((int32_t)buf[i] + 32768L) >> 4);
            UART1_SendInt16(sample_12bit);
            UART1_SendString("\r\n");
        }
    }
}