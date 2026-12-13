#include "NUC100Series.h"

void LCD_SPI3_Write(uint8_t data, uint8_t is_data);

/* Minimal 8x8 font table (covers space ' ' through 'Z') */
static const uint8_t FONT_8x8[][8] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, // ' ' (32)
    /* ... add punctuation/digits 33..64 if needed ... */
    {0x00,0x7C,0x12,0x11,0x12,0x7C,0x00,0x00}, // 'A' (65)
    {0x00,0x7F,0x49,0x49,0x49,0x36,0x00,0x00}, // 'B'
    {0x00,0x3E,0x41,0x41,0x41,0x22,0x00,0x00}, // 'C'
    {0x00,0x7F,0x41,0x41,0x22,0x1C,0x00,0x00}, // 'D'
    {0x00,0x7F,0x49,0x49,0x49,0x41,0x00,0x00}, // 'E'
    {0x00,0x7F,0x09,0x09,0x09,0x01,0x00,0x00}, // 'F'
    {0x00,0x3E,0x41,0x49,0x49,0x7A,0x00,0x00}, // 'G'
    {0x00,0x7F,0x08,0x08,0x08,0x7F,0x00,0x00}, // 'H'
    {0x00,0x00,0x41,0x7F,0x41,0x00,0x00,0x00}, // 'I'
    {0x00,0x20,0x40,0x41,0x3F,0x01,0x00,0x00}, // 'J'
    {0x00,0x7F,0x08,0x14,0x22,0x41,0x00,0x00}, // 'K'
    {0x00,0x7F,0x40,0x40,0x40,0x40,0x00,0x00}, // 'L'
    {0x00,0x7F,0x02,0x0C,0x02,0x7F,0x00,0x00}, // 'M'
    {0x00,0x7F,0x04,0x08,0x10,0x7F,0x00,0x00}, // 'N'
    {0x00,0x3E,0x41,0x41,0x41,0x3E,0x00,0x00}, // 'O'
    {0x00,0x7F,0x09,0x09,0x09,0x06,0x00,0x00}, // 'P'
    {0x00,0x3E,0x41,0x51,0x21,0x5E,0x00,0x00}, // 'Q'
    {0x00,0x7F,0x09,0x19,0x29,0x46,0x00,0x00}, // 'R'
    {0x00,0x46,0x49,0x49,0x49,0x31,0x00,0x00}, // 'S'
    {0x00,0x01,0x01,0x7F,0x01,0x01,0x00,0x00}, // 'T'
    {0x00,0x3F,0x40,0x40,0x40,0x3F,0x00,0x00}, // 'U'
    {0x00,0x1F,0x20,0x40,0x20,0x1F,0x00,0x00}, // 'V'
    {0x00,0x3F,0x40,0x38,0x40,0x3F,0x00,0x00}, // 'W'
    {0x00,0x63,0x14,0x08,0x14,0x63,0x00,0x00}, // 'X'
    {0x00,0x07,0x08,0x70,0x08,0x07,0x00,0x00}, // 'Y'
    {0x00,0x61,0x51,0x49,0x45,0x43,0x00,0x00}  // 'Z'
};

void SYS_Clock_Init()
{
    //unlock the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Enabling the 12 MHz crystal frequency and wait till stable
    CLK -> PWRCON |= (0x01UL << 0);
    while(!(CLK -> CLKSTATUS & (0x01UL << 0)));

    //configure the PLL clock to 48 MHz and wait till clock is stable
    CLK -> PLLCON = CLK_PLLCON_48MHz_HXT;
    while(!(CLK -> CLKSTATUS & (0x01UL << 2)));

    CLK -> CLKSEL0 = (CLK -> CLKSEL0 & ~(0x07UL << 0)) | (0x02UL << 0);
    CLK -> CLKDIV &= ~(0x0FUL << 0);

    SystemCoreClockUpdate();

    //locking the system registers
    SYS -> REGWRPROT = 0x00;
}

void GPIO_Init()
{
    //Unlock the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Configuring the PD.14 as GPIO pin
    SYS -> GPD_MFP &= ~(0x01UL << 14);

    //Configuring the PD.8 , PD.9 , PD.10 ,PD.11 as alternate function pin
    SYS -> GPD_MFP |= (0x01UL << 8)| (0x01UL << 9) | (0x01UL << 10) | (0x01UL << 11);

    //locking the system registers
    SYS -> REGWRPROT = 0x00;

    //configuring the PD.14 as Output pin
    PD -> PMD &= ~(0x03UL << 28);
    PD -> PMD |= (0x01UL << 28);
    PD -> DOUT &= ~(0x01UL << 14);


}

void LCD_SPI3_Init()
{
    // Unlock protected system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    // Enable SPI3 peripheral clock (APBCLK[15])
    CLK -> APBCLK |= (0x01UL << 15);

    // Lock protected system registers
    SYS -> REGWRPROT = 0x00;

    // Set clock divider to 23 for 1 MHz SPI clock: 48 MHz / (2 * (23 + 1))
    SPI3 -> DIVIDER = (23UL << 0);

    // Configure SPI3 as Master, MSB-first, 9-bit frames, clock idle-high, transmit on falling edge (Mode 3)
    SPI3 -> CNTRL = (1UL << 2) | (9UL << 3) | (1UL << 11);
    
    // Enable SPISS30 (active-low) with automatic hardware slave select control
    SPI3 -> SSR = (1UL << 0) | (1UL << 3);
}

void LCD_Init(void)
{
    LCD_SPI3_Write(0xE2, 0);
    for (volatile uint32_t i = 0; i < 50000; i++);

    LCD_SPI3_Write(0xEB, 0);
    LCD_SPI3_Write(0x81, 0);
    LCD_SPI3_Write(0xA0, 0);
    LCD_SPI3_Write(0xC4, 0); /* MY=1 (top & upright) + MX=1 (left-to-right) */
    LCD_SPI3_Write(0xA6, 0);
    LCD_SPI3_Write(0xAF, 0);
}

void LCD_SetCursor(uint8_t page, uint8_t col)
{
    col += 4U;  /* Offset for 132-column UC1601s RAM when MX=1 */
    LCD_SPI3_Write(0xB0U | (page & 0x07U), 0);
    LCD_SPI3_Write(0x00U | (col & 0x0FU), 0);
    LCD_SPI3_Write(0x10U | ((col >> 4) & 0x0FU), 0);
}

void LCD_Clear(void)
{
    for (uint8_t page = 0; page < 8; page++)
    {
        LCD_SetCursor(page, 0);
        for (uint8_t col = 0; col < 128; col++)
        {
            LCD_SPI3_Write(0x00, 1);
        }
    }
}

void LCD_PrintChar(uint8_t page, uint8_t col, char ch)
{
    uint8_t index = 0; /* Default to space */
    if (ch >= 'A' && ch <= 'Z')
    {
        index = (uint8_t)(ch - 'A' + 1);
    }

    LCD_SetCursor(page, col);
    for (uint8_t i = 0; i < 8; i++)
    {
        LCD_SPI3_Write(FONT_8x8[index][i], 1); /* Send each column as Data (is_data = 1) */
    }
}

void LCD_PrintString(uint8_t page, uint8_t col, const char *str)
{
    while (*str != '\0' && col <= 120U)
    {
        LCD_PrintChar(page, col, *str++);
        col += 8U; /* Advance 8 columns to the right for the next character */
    }
}

void LCD_SPI3_Write(uint8_t data, uint8_t is_data)
{
    uint16_t packet = is_data== 1U ? ((uint16_t)data | 0x0100U) : ((uint16_t)data);
    SPI3 -> TX[0] = packet;
    SPI3 -> CNTRL |= (0x01UL << 0);
    while(SPI3 -> CNTRL & (0x01UL << 0));
}

int main()
{
    SYS_Clock_Init();
    GPIO_Init();
    LCD_SPI3_Init();
    LCD_Init();
    LCD_Clear();
    LCD_PrintString(0, 0, "HELLO WORLD");
    while(1)
    {

    }
}