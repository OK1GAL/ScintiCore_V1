#include "header.h"

const sipm_config default_afbr_lyso_config = {
    .carier_id = 1,
    .detector_type = 2,
    .typical_breakdown = 32500000,
    .max_bias = 45000000,
    .tempco = 30000,
    .overvoltage = 5000000,
    .default_bias_temp = 25000,
    .bias_corr_interval = 10000000,
    .energy_offset = 80,
    .energy_mult = 0.306163,
    .intrinsic_kevs = 40000,
    .nGys_coeff = 1,
    .uSvh_coeff = 1};

const sipm_config default_afbr_csi_config = {
    .carier_id = 1,
    .detector_type = 3,
    .typical_breakdown = 32500000,
    .max_bias = 45000000,
    .tempco = 30000,
    .overvoltage = 5000000,
    .default_bias_temp = 25000,
    .bias_corr_interval = 10000000,
    .energy_offset = 80,
    .energy_mult = 0.306163,
    .intrinsic_kevs = 0,
    .nGys_coeff = 1,
    .uSvh_coeff = 1};

const sipm_config default_microfc_csi_config = {
    .carier_id = 1,
    .detector_type = 4,
    .typical_breakdown = 24500000,
    .max_bias = 30000000,
    .tempco = 21500,
    .overvoltage = 1000000,
    .default_bias_temp = 25000,
    .bias_corr_interval = 10000000,
    .energy_offset = 80,
    .energy_mult = 0.306163,
    .intrinsic_kevs = 0,
    .nGys_coeff = 2.412E-6,
    .uSvh_coeff = 8.683E-6};

const sipm_config default_sipm_config = {
    .carier_id = 1,
    .detector_type = 0,
    .typical_breakdown = 5000000,
    .max_bias = 30000000,
    .tempco = 0,
    .overvoltage = 1000000,
    .default_bias_temp = 25000,
    .bias_corr_interval = 10000000,
    .energy_offset = 0,
    .energy_mult = 1,
    .intrinsic_kevs = 0,
    .nGys_coeff = 1,
    .uSvh_coeff = 1};

const meas_config default_meas_config = {
    .board_id = 1,
    .buzzer_en = 0,
    .vibrator_en = 0,
    .debug_mask = 0xffffffffffffffff,
    .debug_print_en = 1,
    .LEDs_en = 1};

uint8_t write_eeprom_single_uint8(uint16_t destination, uint16_t address, uint8_t data)
{
    uint8_t ret = 0;
    uint8_t data_to_send[3] = {0, 0, 0};
    data_to_send[0] = address >> 8;
    data_to_send[1] = address & 0xFF;
    data_to_send[2] = data;
    switch (destination)
    {
    case 0:
        ret = ret + i2c_write_blocking(I2C_PORT, MEAS_MEM_ADDR, data_to_send, 3, 0);
        break;
    case 1:
        ret = ret + i2c_write_blocking(I2C_PORT, SIPM_MEM_ADDR, data_to_send, 3, 0);
        break;
    default:
        break;
    }
    busy_wait_ms(5);
    if (ret == 3)
    {
        return 1;
    }
    else
    {
        return 0;
    }
}
uint8_t read_eeprom_single_uint8(uint16_t destination, uint16_t address)
{
    uint8_t data_to_send[2] = {0, 0};
    uint8_t rxed_data = 0;
    data_to_send[0] = address >> 8;
    data_to_send[1] = address & 0xFF;

    switch (destination)
    {
    case 0:
        i2c_write_blocking(I2C_PORT, MEAS_MEM_ADDR, data_to_send, 2, 1);
        i2c_read_blocking(I2C_PORT, MEAS_MEM_ADDR, &rxed_data, 1, 0);
        break;
    case 1:
        i2c_write_blocking(I2C_PORT, SIPM_MEM_ADDR, data_to_send, 2, 1);
        i2c_read_blocking(I2C_PORT, SIPM_MEM_ADDR, &rxed_data, 1, 0);
        break;
    default:
        break;
    }

    return rxed_data;
}

uint16_t read_eeprom_single_uint16(uint16_t destination, uint16_t start_address)
{
    uint16_t data = read_eeprom_single_uint8(destination, start_address + 1);
    data = data << 8;
    data = data + read_eeprom_single_uint8(destination, start_address);
    return data;
}
uint32_t read_eeprom_single_uint32(uint16_t destination, uint16_t start_address)
{
    uint32_t data = read_eeprom_single_uint8(destination, start_address + 3);
    data = data << 8;
    data = data | read_eeprom_single_uint8(destination, start_address + 2);
    data = data << 8;
    data = data | read_eeprom_single_uint8(destination, start_address + 1);
    data = data << 8;
    data = data | read_eeprom_single_uint8(destination, start_address);
    return data;
}
uint64_t read_eeprom_single_uint64(uint16_t destination, uint16_t start_address)
{
    uint64_t data = read_eeprom_single_uint8(destination, start_address + 7);
    data = data << 8;
    data = data | read_eeprom_single_uint8(destination, start_address + 6);
    data = data << 8;
    data = data | read_eeprom_single_uint8(destination, start_address + 5);
    data = data << 8;
    data = data | read_eeprom_single_uint8(destination, start_address + 4);
    data = data << 8;
    data = data | read_eeprom_single_uint8(destination, start_address + 3);
    data = data << 8;
    data = data | read_eeprom_single_uint8(destination, start_address + 2);
    data = data << 8;
    data = data | read_eeprom_single_uint8(destination, start_address + 1);
    data = data << 8;
    data = data | read_eeprom_single_uint8(destination, start_address);
    return data;
}

uint8_t write_eeprom_single_uint64(uint16_t destinantion, uint16_t start_address, uint64_t data)
{
    uint8_t ret = 0;
    for (uint i = 0; i < 8; i++)
    {
        ret = ret + write_eeprom_single_uint8(destinantion, start_address + i, (data >> (i * 8)) & 0xff);
    }
    if (ret == 8)
    {
        return 1;
    }
    else
    {
        return 0;
    }
}
uint8_t write_eeprom_single_uint32(uint16_t destinantion, uint16_t start_address, uint32_t data)
{
    uint8_t ret = 0;
    for (uint i = 0; i < 4; i++)
    {
        ret = ret + write_eeprom_single_uint8(destinantion, start_address + i, (data >> (i * 8)) & 0xff);
    }
    if (ret == 4)
    {
        return 1;
    }
    else
    {
        return 0;
    }
}
uint8_t write_eeprom_single_uint16(uint16_t destinantion, uint16_t start_address, uint16_t data)
{
    uint8_t ret = 0;
    for (uint i = 0; i < 2; i++)
    {
        ret = ret + write_eeprom_single_uint8(destinantion, start_address + i, (data >> (i * 8)) & 0xff);
    }
    if (ret == 2)
    {
        return 1;
    }
    else
    {
        return 0;
    }
}

uint8_t write_eeprom_double(uint16_t destination, uint16_t start_address, double data)
{
    union
    {
        double d;
        uint64_t u64;
    } converter;
    converter.d = data;
    //printf("write: dest: %d  start_address: %d  data: %llu  double: %f\n\r", destination, start_address, converter.u64, converter.d);
    return write_eeprom_single_uint64(destination, start_address, converter.u64);
}

double read_eeprom_double(uint16_t destination, uint16_t start_address)
{
    union
    {
        double d;
        uint64_t u64;
    } converter;

    // Reuse your existing 64-bit read function
    converter.u64 = read_eeprom_single_uint64(destination, start_address);
    //printf("read: dest: %d  start_address: %d  data: %llu  double: %f\n\r", destination, start_address, converter.u64, converter.d);
    return converter.d;
}

void load_config_from_eeprom()
{
    if (sipm_read_full_config(&current_sipm_config))
    {
        printf("SiPM config loaded.\n\r");
    }
    else
    {
        printf("SiPM config not loaded!\n\r");
        printf("Default SiPM config loaded!\n\r");
    }

    if (meas_read_full_config(&current_meas_config))
    {
        printf("Meas config loaded.\n\r");
    }
    else
    {
        printf("Meas config not loaded!\n\r");
        printf("Default Meas config loaded!\n\r");
    }
}

uint8_t sipm_eeprom_write_default(uint16_t _sipm_carier_ID, uint8_t _sipm_type)
{
    if (_sipm_carier_ID > 0)
    {
        if (_sipm_type > 0)
        {
            if (_sipm_type == 2) // afbr + lyso
            {
                sipm_write_full_config(default_afbr_lyso_config);
                write_eeprom_single_uint16(SIPM_DESTINATION, SIPM_ID_ADDR, _sipm_carier_ID);
            }
            else if (_sipm_type == 3) // afbr + csi
            {
                sipm_write_full_config(default_afbr_csi_config);
                write_eeprom_single_uint16(SIPM_DESTINATION, SIPM_ID_ADDR, _sipm_carier_ID);
            }
            else if (_sipm_type == 4) // microfc + csi
            {
                sipm_write_full_config(default_microfc_csi_config);
                write_eeprom_single_uint16(SIPM_DESTINATION, SIPM_ID_ADDR, _sipm_carier_ID);
            }
            else
            {
                printf("Invalid type.\n\r");
            }
        }
        else
        {
            printf("Invalid type.\n\r");
        }
    }
    else
    {
        printf("Invalid ID.\n\r");
    }
}

uint8_t meas_eeprom_write_default(uint16_t _meas_ID)
{
    if (_meas_ID > 0)
    {
        meas_write_full_config(default_meas_config);
        write_eeprom_single_uint16(MEAS_DESTINATION, MEAS_ID_ADDR, _meas_ID);
    }
    else
    {
        printf("Invalid ID.\n\r");
    }
}

uint8_t sipm_write_full_config(sipm_config _config)
{
    uint8_t _ret = 0;
    _ret = _ret + write_eeprom_single_uint16(SIPM_DESTINATION, SIPM_ID_ADDR, _config.carier_id);
    _ret = _ret + write_eeprom_single_uint8(SIPM_DESTINATION, SIPM_TYPE_ADDR, _config.detector_type);
    _ret = _ret + write_eeprom_single_uint32(SIPM_DESTINATION, SIPM_TYP_BREAKDOWN_ADDR, _config.typical_breakdown);
    _ret = _ret + write_eeprom_single_uint32(SIPM_DESTINATION, SIPM_MAX_BIAS_ADDR, _config.max_bias);
    _ret = _ret + write_eeprom_single_uint32(SIPM_DESTINATION, SIPM_TEMPCO_ADDR, _config.tempco);
    _ret = _ret + write_eeprom_single_uint32(SIPM_DESTINATION, SIPM_OVERVOLTAGE_ADDR, _config.overvoltage);
    _ret = _ret + write_eeprom_single_uint32(SIPM_DESTINATION, SIPM_DEFAULT_BIAS_TEMP_ADDR, _config.default_bias_temp);
    _ret = _ret + write_eeprom_single_uint32(SIPM_DESTINATION, SIPM_BIAS_CORRECTION_INTERVAL_ADDR, _config.bias_corr_interval);
    _ret = _ret + set_energy_offset(_config.energy_offset);
    _ret = _ret + set_energy_multiplier(_config.energy_mult);
    _ret = _ret + set_intrinsic_energy(_config.intrinsic_kevs);
    _ret = _ret + write_eeprom_double(SIPM_DESTINATION, SIPM_NGYS_COEFF_ADDR, _config.nGys_coeff);
    _ret = _ret + write_eeprom_double(SIPM_DESTINATION, SIPM_USVH_COEFF_ADDR, _config.uSvh_coeff);

    if (_ret == 13)
    {
        return 1;
    }
    return 0;
}

uint8_t sipm_read_full_config(sipm_config *_config)
{
    if (read_eeprom_single_uint16(SIPM_DESTINATION, SIPM_ID_ADDR) != 0xffff)
    {
        internal_errors = bit_clear(internal_errors, 1);
        _config->carier_id = read_eeprom_single_uint16(SIPM_DESTINATION, SIPM_ID_ADDR);
        if (read_eeprom_single_uint8(SIPM_DESTINATION, SIPM_TYPE_ADDR) != 0xff)
        {
            internal_errors = bit_clear(internal_errors, 2);
            _config->detector_type = read_eeprom_single_uint8(SIPM_DESTINATION, SIPM_TYPE_ADDR);
            _config->typical_breakdown = read_eeprom_single_uint32(SIPM_DESTINATION, SIPM_TYP_BREAKDOWN_ADDR);
            _config->max_bias = read_eeprom_single_uint32(SIPM_DESTINATION, SIPM_MAX_BIAS_ADDR);
            _config->tempco = read_eeprom_single_uint32(SIPM_DESTINATION, SIPM_TEMPCO_ADDR);
            _config->overvoltage = read_eeprom_single_uint32(SIPM_DESTINATION, SIPM_OVERVOLTAGE_ADDR);
            _config->default_bias_temp = read_eeprom_single_uint32(SIPM_DESTINATION, SIPM_DEFAULT_BIAS_TEMP_ADDR);
            _config->bias_corr_interval = read_eeprom_single_uint32(SIPM_DESTINATION, SIPM_BIAS_CORRECTION_INTERVAL_ADDR);
            _config->energy_offset = read_eeprom_single_uint16(SIPM_DESTINATION, SIPM_ENERGY_OFFSET_ADDR);
            _config->energy_mult = (float)(read_eeprom_single_uint32(SIPM_DESTINATION, SIPM_ENERGY_MULT_ADDR)) / 1000.f;
            _config->intrinsic_kevs = read_eeprom_single_uint32(SIPM_DESTINATION, SIPM_INTRINSIC_ENERGY_ADDR);
            _config->nGys_coeff = read_eeprom_double(SIPM_DESTINATION, SIPM_NGYS_COEFF_ADDR);
            _config->uSvh_coeff = read_eeprom_double(SIPM_DESTINATION, SIPM_USVH_COEFF_ADDR);
        }
        return 1;
    }
    else
    {
        *_config = default_sipm_config;
    }

    return 0;
}

uint8_t meas_write_full_config(meas_config _config)
{
    uint8_t _ret = 0;
    _ret = _ret + write_eeprom_single_uint16(MEAS_DESTINATION, MEAS_ID_ADDR, _config.board_id);
    _ret = _ret + write_eeprom_single_uint8(MEAS_DESTINATION, MEAS_VIBRATOR_EN_ADDR, _config.vibrator_en);
    _ret = _ret + write_eeprom_single_uint8(MEAS_DESTINATION, MEAS_BUZZER_EN_ADDR, _config.buzzer_en);
    _ret = _ret + write_eeprom_single_uint64(MEAS_DESTINATION, MEAS_DEBUG_MASK_ADDR, _config.debug_mask);
    _ret = _ret + write_eeprom_single_uint8(MEAS_DESTINATION, MEAS_DEBUG_PRINT_STATE_ADDR, _config.debug_print_en);
    _ret = _ret + write_eeprom_single_uint8(MEAS_DESTINATION, MEAS_LEDS_STATE_ADDR, _config.LEDs_en);
    _ret = _ret + write_eeprom_single_uint16(MEAS_DESTINATION, MEAS_INDICATOR_DIVIDER_ADDR, _config.indicator_cps_divder);
    if (_ret == 7)
    {
        return 1;
    }
    return 0;
}

uint8_t meas_read_full_config(meas_config *_config)
{
    if (read_eeprom_single_uint16(MEAS_DESTINATION, MEAS_ID_ADDR) != 0xffff)
    {
        internal_errors = bit_clear(internal_errors, 6);
        _config->board_id = read_eeprom_single_uint16(MEAS_DESTINATION, MEAS_ID_ADDR);
        _config->buzzer_en = read_eeprom_single_uint8(MEAS_DESTINATION, MEAS_BUZZER_EN_ADDR);
        _config->vibrator_en = read_eeprom_single_uint8(MEAS_DESTINATION, MEAS_VIBRATOR_EN_ADDR);
        _config->debug_mask = read_eeprom_single_uint64(MEAS_DESTINATION, MEAS_DEBUG_MASK_ADDR);
        _config->debug_print_en = read_eeprom_single_uint8(MEAS_DESTINATION, MEAS_DEBUG_PRINT_STATE_ADDR);
        _config->LEDs_en = read_eeprom_single_uint8(MEAS_DESTINATION, MEAS_LEDS_STATE_ADDR);
        _config->indicator_cps_divder = read_eeprom_single_uint16(MEAS_DESTINATION, MEAS_INDICATOR_DIVIDER_ADDR);
        return 1;
    }
    else
    {
        *_config = default_meas_config;
    }

    return 0;
}