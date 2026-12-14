#include "NUC100Series.h"

void SYS_Clock_Init(void)
{
    //Unlocking the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Enable the 12 MHz High Frequency External Crystal
    CLK -> PWRCON |= (0x01UL << 0);
    while(!(CLK -> CLKSTATUS & (0x01UL << 0)));

    // Pure register equivalent of CLK_PLLCON_48MHz_HXT (0x0000C22EUL):
    // OUT_DV = 1 (div 2) [15:14], IN_DV = 0 (div 2) [13:9], FB_DV = 14 (mul 16) [8:0]
    CLK->PLLCON = (0x01UL << 14) | (0x00UL << 9) | (14UL << 0);

    while(!(CLK -> CLKSTATUS & (0x01UL << 2)));

    //Selecting the PLL lock as the core clock
    CLK -> CLKSEL0 = (CLK -> CLKSEL0 & ~(0x07UL << 0)) | (0x02UL << 0);
    CLK -> CLKDIV &= ~(0x0FUL << 0);

    //updating the core clock
    SystemCoreClockUpdate();

    //locking the system registers
    SYS -> REGWRPROT = 0x00;
}

void GPIO_Init()
{
    //unlock the system register
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Configuring the PC.12 
    SYS -> GPC_MFP &= ~(0x01UL << 12);

    //Configuring the PB.4 and PB.5 as Alternate function pin
    SYS -> GPB_MFP &= ~(0x03UL << 4);
    SYS -> GPB_MFP |= (0x03UL << 4);

    //Configuring the PA.10 (I2C1SDA) and PA.11 (I2C1SCL) as alternate function pin
    SYS -> GPA_MFP &= ~(0x03UL << 10);
    SYS -> GPA_MFP |= (0x03UL << 10);

    //locking the system registers
    SYS -> REGWRPROT = 0x00;

    PC -> PMD &= ~(0x03UL << 24);
    PC -> PMD |= (0x01UL << 24);
    PC -> DOUT |= (0x01UL << 12);
}

//UART Initialization
void UART1_Init()
{
    //unlock the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    //Enable the clock to the UART
    CLK -> APBCLK |= (0x01UL << 17);
    CLK -> CLKSEL1 = (CLK -> CLKSEL1 & ~(0x03UL << 24)) | (0x01UL << 24);
    CLK->CLKDIV &= ~(0x0FUL << 8);

    //locking the system registers
    SYS -> REGWRPROT = 0x00;

    UART1 -> LCR = (0x03UL << 0);
    UART1 -> FCR = (0x03UL << 1);
    UART1 -> BAUD = 310UL;
    
}

//sending string through UART
void UART1_SendString(const char *str)
{
    if(str == NULL) return;
    while(*str != '\0')
    {
        while(UART1 -> FSR & (0x01UL << 23));
        UART1 -> THR = (uint8_t)(*str);
        str++;
    }
}

void I2C1_Init()
{
    //unlock the system registers
    SYS -> REGWRPROT = 0x59;
    SYS -> REGWRPROT = 0x16;
    SYS -> REGWRPROT = 0x88;

    CLK -> APBCLK |= (0x01UL << 9);

    //lock the system register
    SYS -> REGWRPROT = 0x00;

    I2C1 -> I2CLK = 119UL;
    I2C1 -> I2CON = (0x01UL << 6);
}

uint8_t I2C1_Step(uint32_t ctrlFlags, uint32_t expectedStatus)
{
    I2C1->I2CON = (0x01UL << 6) | (0x01UL << 3) | ctrlFlags;
    while (!(I2C1->I2CON & (0x01UL << 3)));
    return (I2C1->I2CSTATUS == expectedStatus);
}

uint8_t I2C1_Stop(void)
{
    I2C1->I2CON = (0x01UL << 6) | (0x01UL << 3) | (0x01UL << 4);
    while (I2C1->I2CON & (0x01UL << 4));
    return 0;
}

uint8_t I2C1_EEPROM_WriteString(uint16_t memAddress, const char *str)
{
    if (str == NULL) return 0;

    // 1. Start condition
    if (!I2C1_Step((0x01UL << 5), 0x08UL)) return I2C1_Stop();

    // 2. Slave address + Write (0xA0)
    I2C1->I2CDAT = 0xA0UL;
    if (!I2C1_Step(0x00UL, 0x18UL)) return I2C1_Stop();

    // 3. Higher Memory Address
    I2C1->I2CDAT = (uint8_t)(memAddress >> 8);
    if (!I2C1_Step(0x00UL, 0x28UL)) return I2C1_Stop();

    // 4. Lower Memory Address
    I2C1->I2CDAT = (uint8_t)(memAddress & 0xFFUL);
    if (!I2C1_Step(0x00UL, 0x28UL)) return I2C1_Stop();

    // 5. Write string bytes (keep within a single 32-byte page)
    while (*str != '\0')
    {
        I2C1->I2CDAT = (uint8_t)(*str);
        if (!I2C1_Step(0x00UL, 0x28UL)) return I2C1_Stop();
        str++;
    }

    I2C1 -> I2CDAT = 0x00;
    if (!I2C1_Step(0x00UL, 0x28UL)) return I2C1_Stop();

    // 6. Stop condition to start internal EEPROM write cycle
    I2C1_Stop();

    // 7. ACK polling until 24LC64 finishes internal write (~5 ms max)
    while (1)
    {
        if (!I2C1_Step((0x01UL << 5), 0x08UL)) return I2C1_Stop();
        I2C1->I2CDAT = 0xA0UL;
        if (I2C1_Step(0x00UL, 0x18UL))
        {
            I2C1_Stop();
            break;
        }
        I2C1_Stop();
    }

    return 1;
}

uint8_t I2C1_EEPROM_ReadString(uint16_t memAddress, uint8_t *buf, uint16_t maxLen)
{
    if (buf == NULL || maxLen == 0U) return 0;

    // 1. START condition -> 0x08
    if (!I2C1_Step((0x01UL << 5), 0x08UL)) return I2C1_Stop();

    // 2. Slave address + Write (0xA0) to set internal pointer -> 0x18
    I2C1->I2CDAT = 0xA0UL;
    if (!I2C1_Step(0x00UL, 0x18UL)) return I2C1_Stop();

    // 3. High byte of 16-bit memory address -> 0x28
    I2C1->I2CDAT = (uint8_t)(memAddress >> 8);
    if (!I2C1_Step(0x00UL, 0x28UL)) return I2C1_Stop();

    // 4. Low byte of 16-bit memory address -> 0x28
    I2C1->I2CDAT = (uint8_t)(memAddress & 0xFFUL);
    if (!I2C1_Step(0x00UL, 0x28UL)) return I2C1_Stop();

    // 5. Repeated START -> 0x10
    if (!I2C1_Step((0x01UL << 5), 0x10UL)) return I2C1_Stop();

    // 6. Slave address + Read (0xA1) -> 0x40
    I2C1->I2CDAT = 0xA1UL;
    if (!I2C1_Step(0x00UL, 0x40UL)) return I2C1_Stop();

    // 7. Read bytes until '\0' or buffer limit (leave 1 byte for '\0' + NACK termination)
    uint16_t i = 0;
    while (i < (maxLen - 1U))
    {
        // Clock in next byte and return ACK (AA = bit 2) -> 0x50
        if (!I2C1_Step((0x01UL << 2), 0x50UL)) return I2C1_Stop();

        uint8_t ch = (uint8_t)(I2C1->I2CDAT);
        if (ch == '\0')
        {
            buf[i] = '\0';
            break;
        }
        buf[i++] = (char)ch;
    }
    buf[i] = '\0';

    // 8. Final read with NACK (AA = 0) -> 0x58 so EEPROM releases SDA before STOP
    if (!I2C1_Step(0x00UL, 0x58UL)) return I2C1_Stop();

    // 9. STOP condition -> 0xF8
    I2C1_Stop();
    return 1;
}


int main(void)
{
    SYS_Clock_Init();
    GPIO_Init();
    UART1_Init();
    UART1_SendString("hello\r\n");
    I2C1_Init();
    if(I2C1_EEPROM_WriteString(0x0000, "Hello"))
    {
        UART1_SendString("Data written successfully\r\n");
    }
    uint8_t buffer[32];
    if(I2C1_EEPROM_ReadString(0x0000,buffer,sizeof(buffer)))
    {
        UART1_SendString((const char *)buffer);
        UART1_SendString("\r\n");
    }
    while(1)
    {
        PC -> DOUT ^= (0x01UL << 12);
        for(volatile uint32_t i = 0;i < 1000000;i++)
        {

        }
    }
}