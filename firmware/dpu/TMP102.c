
#include "header.h"

void init_TMP102()
{
    TMP102_setConversionRate(2);
    TMP102_setExtendedMode(0);
}


void TMP102_openPointerRegister(uint8_t pointerReg)
{
    //eightbitbuf[0] = pointerReg;
    i2c_write_blocking(I2C_PORT, TEMP_ADDR, &pointerReg, 1, 0);
}

uint8_t TMP102_readRegister(bool registerNumber)
{
    uint8_t registerByte[2]; // We'll store the data from the registers here

    // Read current configuration register value
    i2c_read_blocking(I2C_PORT, TEMP_ADDR, registerByte,2, false); // Read two bytes from TMP102

    return registerByte[registerNumber];
}

void TMP102_setConversionRate(uint8_t rate)
{
    uint8_t registerByte[2]; // Store the data from the register here
    rate = rate & 0x03;      // Make sure rate is not set higher than 3.

    // Change pointer address to configuration register (0x01)
    TMP102_openPointerRegister(CONFIG_REGISTER);

    // Read current configuration register value
    registerByte[0] = TMP102_readRegister(0);
    registerByte[1] = TMP102_readRegister(1);

    // Load new conversion rate
    registerByte[1] &= 0x3F;      // Clear CR0/1 (bit 6 and 7 of second byte)
    registerByte[1] |= rate << 6; // Shift in new conversion rate

    // Set configuration registers
    i2c_write_blocking(I2C_PORT, TEMP_ADDR, registerByte, 2, 0);
}

void TMP102_setExtendedMode(bool mode)
{
  uint8_t registerByte[2]; // Store the data from the register here

  // Change pointer address to configuration register (0x01)
  TMP102_openPointerRegister(CONFIG_REGISTER);

  // Read current configuration register value
  registerByte[0] = TMP102_readRegister(0);
  registerByte[1] = TMP102_readRegister(1);

  // Load new value for extention mode
  registerByte[1] &= 0xEF;      // Clear EM (bit 4 of second byte)
  registerByte[1] |= mode << 4; // Shift in new exentended mode bit

  // Set configuration registers
  i2c_write_blocking(I2C_PORT, TEMP_ADDR, registerByte, 2, 0);
}


float last_temp = 0;
float TMP102_readTempC(void)
{
  uint8_t registerByte[2]; // Store the data from the register here
  int16_t digitalTemp;     // Temperature stored in TMP102 register

  // Read Temperature
  // Change pointer address to temperature register (0)
  TMP102_openPointerRegister(TEMPERATURE_REGISTER);
  // Read from temperature register
  registerByte[0] = TMP102_readRegister(0);
  registerByte[1] = TMP102_readRegister(1);

  if (registerByte[0] == 0xFF && registerByte[1] == 0xFF)
  {
    return 0xffff;
  }

  // Bit 0 of second byte will always be 0 in 12-bit readings and 1 in 13-bit
  if (registerByte[1] & 0x01) // 13 bit mode
  {
    // Combine bytes to create a signed int
    digitalTemp = ((registerByte[0]) << 5) | (registerByte[1] >> 3);
    // Temperature data can be + or -, if it should be negative,
    // convert 13 bit to 16 bit and use the 2s compliment.
    if (digitalTemp > 0xFFF)
    {
      digitalTemp |= 0xE000;
    }
  }
  else // 12 bit mode
  {
    // Combine bytes to create a signed int
    digitalTemp = ((registerByte[0]) << 4) | (registerByte[1] >> 4);
    // Temperature data can be + or -, if it should be negative,
    // convert 12 bit to 16 bit and use the 2s compliment.
    if (digitalTemp > 0x7FF)
    {
      digitalTemp |= 0xF000;
    }
  }
  // Convert digital reading to analog temperature (1-bit is equal to 0.0625 C)
  last_temp = (float)digitalTemp * 0.0625;
  return digitalTemp * 0.0625;
}