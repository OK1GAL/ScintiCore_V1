#include "header.h"

uint32_t writeDACreg(uint32_t value, uint32_t mode)
{
    uint32_t txdatareg = 0;
    value = value << 6;
    mode = mode << 22;
    txdatareg = value | mode;
    uint8_t current_bit = 0;
    gpio_put(BIAS_SYNC,0);
    for (uint8_t i = 0; i <24; i++)
    {
        gpio_put(BIAS_DATA, (txdatareg >> 23-i) & 0x01);
        gpio_put(BIAS_CLK,1);
        busy_wait_us(1);
        gpio_put(BIAS_CLK,0);
        busy_wait_us(1);
    }
    gpio_put(BIAS_SYNC,1);
    return txdatareg;
}

void setDACvoltageuV(uint32_t voltageuv)
{
    if (voltageuv>dac_uV_limit)
    {
        voltageuv = dac_uV_limit;
    }
    
    uint16_t rawdacdata = 0;
    voltageuv = voltageuv/dac_uV_per_bit;
    rawdacdata = voltageuv;
    writeDACreg(rawdacdata,DAC_NORMAL_MODE);
}

int32_t current_bias_voltage = 0;
void setBIASvoltageuV(uint32_t voltageuv)
{
    if (voltageuv>current_sipm_config.max_bias)
    {
        voltageuv = current_sipm_config.max_bias;
    }
    current_bias_voltage = voltageuv;
    uint16_t rawdacdata = 0;
    voltageuv = voltageuv/bias_uV_per_bit;
    rawdacdata = voltageuv;
    writeDACreg(rawdacdata,DAC_NORMAL_MODE);
}