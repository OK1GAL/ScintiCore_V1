#include "header.h"

void BIAS_ON()
{
    gpio_put(BIAS_NSHDN, 1);
}

void BIAS_OFF()
{
    gpio_put(BIAS_NSHDN, 0);
}
uint8_t invoke_bias_update = 0;

uint64_t last_bias_correction = 0;
void handle_BIAS_temp_correction()
{
    if ((time_us_64() > last_bias_correction + current_sipm_config.bias_corr_interval) || invoke_bias_update)
    {
        float temp_difference = ((float)(current_sipm_config.default_bias_temp) / 1000.f) - TMP102_readTempC();
        int32_t target_voltage_uV = current_sipm_config.typical_breakdown + current_sipm_config.overvoltage + (uint32_t)(temp_difference * (float)current_sipm_config.tempco);
        setBIASvoltageuV(target_voltage_uV);
        if (invoke_bias_update)
        {
            invoke_bias_update = 0;
        }
        
        last_bias_correction = time_us_64();
    }

    // printf("Current temperature: %f Difference: %f Voltage: %d", TMP102_readTempC(), temp_difference, target_voltage_uV);
}

uint32_t read_bias_adc_uv()
{
    uint32_t value = 0;
    set_ADC_input(MUX_SiPM_V_INPUT);
    adc_select_input(MUX_ADC_CHANNEL);
    value = adc_read();
    value = value * ADC_uV_PER_BIT;
    value = value * 13;
    return value;
}

uint64_t last_bias_tolerance_check = 0;
void handle_bias_tolerance_check()
{
    if (time_us_64() > last_bias_tolerance_check + current_sipm_config.bias_corr_interval)
    {
        uint32_t adc_bias = read_bias_adc_uv();
        if ((current_bias_voltage - max_adc_bias_deviation_from_setpoint_uV) <= adc_bias && adc_bias <= (current_bias_voltage + max_adc_bias_deviation_from_setpoint_uV))
        {
            internal_errors = bit_clear(internal_errors, 4);
        }
        else
        {
            internal_errors = bit_set(internal_errors, 4);
        }
        last_bias_tolerance_check = time_us_64();
    }
}

uint8_t set_overvoltage(uint32_t _ovv)
{
    current_sipm_config.overvoltage = _ovv;
    invoke_bias_update = 1;
    if (write_eeprom_single_uint32(SIPM_DESTINATION, SIPM_OVERVOLTAGE_ADDR, current_sipm_config.overvoltage))
    {
        printf("Overvoltage set to %lu\n", current_sipm_config.overvoltage);
        return 1;
    }
    else
    {
        printf("Overvoltage to %lu failed!\n", current_sipm_config.overvoltage);
        return 0;
    }

    return 0;
}

uint8_t set_breakdown_voltage(uint32_t _brv)
{
    current_sipm_config.typical_breakdown = _brv;
    invoke_bias_update = 1;
    if (write_eeprom_single_uint32(SIPM_DESTINATION, SIPM_TYP_BREAKDOWN_ADDR, current_sipm_config.typical_breakdown))
    {
        printf("Breakdown voltage set to %lu\n", current_sipm_config.typical_breakdown);
        return 1;
    }
    else
    {
        printf("Breakdown voltage to %lu failed!\n", current_sipm_config.typical_breakdown);
        return 0;
    }

    return 0;
}