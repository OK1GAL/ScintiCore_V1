#include "header.h"

uint8_t rx_buffer[32];
uint8_t tx_buffer[550];
uint8_t rx_msg_ready = 0;

static const uint32_t PRESET_BAUDRATES[] = {
    9600,   // Index 0
    57600,  // Index 1
    115200, // Index 2 (Default boot)
    921600, // Index 3
    2000000 // Index 4
};
#define PRESET_BAUDRATE_COUNT (sizeof(PRESET_BAUDRATES) / sizeof(PRESET_BAUDRATES[0]))

typedef union
{
    float f;
    uint8_t b[4];
} float_converter_t;

uint8_t compare_header(const char *header); // compares the rx buffer header and returns 0 if not equal
uint8_t set_header(const char *header);     // sets the tx header with 3 letters as an argument

void uart_rx_irq_handler()
{
    if (current_meas_config.LEDs_en)
    {
        gpio_put(UART_ACT_LED, 1);
    }
    // disable_all_interrupts();
    while (uart_is_readable(UART_PORT))
    {
        uint8_t c = uart_getc(UART_PORT);
        if (c == '$')
        {
            rx_buffer[0] = c;
            for (int i = 1; i < 16; i++)
            {
                rx_buffer[i] = uart_getc(UART_PORT);
            }
            rx_msg_ready = 1;
            break;
        }
    }
}

uint8_t tx_checksum(uint16_t size)
{
    uint8_t checksum;
    for (int i = 0; i < size; i++)
    {
        checksum += tx_buffer[i];
    }
    return checksum;
}

void serial_commands_handler()
{
    if (rx_msg_ready)
    {
        if (compare_header("RUS")) // Read unit status
        {
            set_header("RUS");
            for (int i = 4; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("RCS")) // Read counts per second
        {
            set_header("RCS");
            tx_buffer[4] = counts_per_second;
            tx_buffer[5] = counts_per_second >> 8;

            for (int i = 6; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("RDT")) // Read detector temperature
        {
            uint32_t temp_to_send = 0x7fffffff + (int)(TMP102_readTempC() * 1000);
            // printf(temp_to_send);
            set_header("RDT");
            tx_buffer[4] = temp_to_send;
            tx_buffer[5] = temp_to_send >> 8;
            tx_buffer[6] = temp_to_send >> 16;
            tx_buffer[7] = temp_to_send >> 24;

            for (int i = 8; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("RBV")) // Read bias voltage
        {
            set_header("RBV");
            if (rx_buffer[4] == 0)
            {
                tx_buffer[4] = current_bias_voltage;
                tx_buffer[5] = current_bias_voltage >> 8;
                tx_buffer[6] = current_bias_voltage >> 16;
                tx_buffer[7] = current_bias_voltage >> 24;
            }
            else
            {
                uint32_t adc_bias_voltage = read_bias_adc_uv();
                tx_buffer[4] = adc_bias_voltage;
                tx_buffer[5] = adc_bias_voltage >> 8;
                tx_buffer[6] = adc_bias_voltage >> 16;
                tx_buffer[7] = adc_bias_voltage >> 24;
            }

            for (int i = 8; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("RIL")) // Read interupt level
        {
            uint16_t int_level_to_tx = 0;
            set_header("RIL");
            int_level_to_tx = read_INT_level();
            tx_buffer[4] = int_level_to_tx;
            tx_buffer[5] = int_level_to_tx >> 8;

            for (int i = 6; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("SPS")) // Set peripheral state
        {
            if (rx_buffer[9] == 1)
            {
                vibrator_enable(rx_buffer[4]);
            }
            if (rx_buffer[10] == 1)
            {
                buzzer_enable(rx_buffer[5]);
            }

            set_header("SPS");
            tx_buffer[4] = 1;

            for (int i = 5; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("RHG")) // Read single histogram value
        {
            uint16_t hist_index = 0;
            set_header("RHG");

            hist_index = rx_buffer[4] + (rx_buffer[5] << 8);

            if (hist_index > 4095)
            {
                hist_index = 4095;
            }

            tx_buffer[4] = histogram[hist_index];
            tx_buffer[5] = histogram[hist_index] >> 8;
            tx_buffer[6] = histogram[hist_index] >> 16;
            tx_buffer[7] = histogram[hist_index] >> 24;

            for (int i = 8; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("RPS")) // Read peripheral state
        {
            set_header("RPS");
            tx_buffer[4] = current_meas_config.vibrator_en;
            tx_buffer[5] = current_meas_config.buzzer_en;

            for (int i = 6; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("SRH")) // Clear histogram
        {
            for (int i = 0; i < 4096; i++)
            {
                histogram[i] = 0;
            }

            set_header("SRH");
            rx_buffer[4] = 1;

            for (int i = 5; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("SED")) // Write to EEPROM
        {
            uint8_t ret = 0;
            uint16_t write_addr = rx_buffer[5] + (rx_buffer[6] << 8);

            write_eeprom_single_uint8(rx_buffer[4], write_addr, rx_buffer[7]);
            printf("writing data writeaddr: %d data: %d ret: %d\n", write_addr, rx_buffer[7], ret);
            load_config_from_eeprom();
            if (read_eeprom_single_uint8(rx_buffer[4], write_addr) == rx_buffer[7])
            {
                ret = 1;
                printf("data writen successfully writeaddr: %d data: %d ret: %d\n", write_addr, rx_buffer[7], ret);
            }
            else
            {
                ret = 0;
                printf("unsuccessfull writeaddr: %d data: %d ret: %d\n", write_addr, rx_buffer[7], ret);
            }

            set_header("SED");
            tx_buffer[4] = ret;

            for (int i = 5; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("RHB")) // read 256 value block of histogram
        {
            // 4096 x uint16 split into 32 blocks
            // Request: $RHB[block number (one byte)][free space filled with XXX][checksum]\n
            // Response: $RHB[512 bytes(128 values)][checksum]\n
            uint8_t block_num = rx_buffer[4];
            set_header("RHB");

            for (uint16_t i = 0; i < 128; i++)
            {
                tx_buffer[4 + (i * 4)] = histogram[128 * block_num + i];
                tx_buffer[5 + (i * 4)] = histogram[128 * block_num + i] >> 8;
                tx_buffer[6 + (i * 4)] = histogram[128 * block_num + i] >> 16;
                tx_buffer[7 + (i * 4)] = histogram[128 * block_num + i] >> 24;
            }
            tx_buffer[516] = tx_checksum(516);
            tx_buffer[517] = '\n';
            send_payload(518);
        }
        else if (compare_header("SEO")) // Set energy offset
        {
            uint16_t rxed_offset = rx_buffer[4] + (rx_buffer[5] << 8);
            set_header("SEO");
            tx_buffer[4] = set_energy_offset(rxed_offset);

            for (int i = 5; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("REO")) // Read energy offset
        {
            uint16_t offset_totx = current_sipm_config.energy_offset;
            set_header("REO");
            tx_buffer[4] = offset_totx;
            tx_buffer[5] = offset_totx >> 8;
            for (int i = 6; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("SEM")) // Set energy multiplier
        {
            uint32_t rxed_mult = rx_buffer[4] + (rx_buffer[5] << 8) + (rx_buffer[6] << 16) + (rx_buffer[7] << 24);
            set_header("SEM");
            tx_buffer[4] = set_energy_multiplier(rxed_mult / 1000.f);
            for (int i = 5; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("REM")) // Read energy multiplier
        {
            // FIX: Scale the float back up by 1000 before casting to uint32_t
            uint32_t mult_totx = (uint32_t)(current_sipm_config.energy_mult * 1000.f);

            set_header("REM");
            tx_buffer[4] = mult_totx;
            tx_buffer[5] = mult_totx >> 8;
            tx_buffer[6] = mult_totx >> 16;
            tx_buffer[7] = mult_totx >> 24;

            for (int i = 8; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("RDE")) // Read energy per second
        {
            uint32_t energy_per_second_kev_totx = (uint32_t)energy_per_second_kev;
            set_header("RDE");
            tx_buffer[4] = energy_per_second_kev_totx;
            tx_buffer[5] = energy_per_second_kev_totx >> 8;
            tx_buffer[6] = energy_per_second_kev_totx >> 16;
            tx_buffer[7] = energy_per_second_kev_totx >> 24;
            for (int i = 8; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("RDG")) // Read absorbed dose
        {
            float_converter_t converter;
            converter.f = absorbed_energy_per_second_nGy;
            set_header("RDG");
            tx_buffer[4] = converter.b[0];
            tx_buffer[5] = converter.b[1];
            tx_buffer[6] = converter.b[2];
            tx_buffer[7] = converter.b[3];
            for (int i = 8; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("RDS")) // Read equivalent dose
        {
            float_converter_t converter;
            converter.f = equivalent_dose_per_hour_uSv_h;
            set_header("RDS");
            tx_buffer[4] = converter.b[0];
            tx_buffer[5] = converter.b[1];
            tx_buffer[6] = converter.b[2];
            tx_buffer[7] = converter.b[3];
            for (int i = 8; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("SCH")) // Read energy per second
        {
            set_header("SCH");
            for (int i = 4; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
            for (int i = 0; i < 4096; i++)
            {
                histogram[i] = 0;
            }
        }
        else if (compare_header("RST")) // Read detector type
        {
            set_header("RST");
            tx_buffer[4] = current_sipm_config.detector_type; // Assuming this is your variable

            for (int i = 5; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("SID")) // Set indicator divider
        {
            uint16_t rxed_divider = rx_buffer[4] + (rx_buffer[5] << 8);
            set_header("SID");
            tx_buffer[4] = set_indicator_cps_divider(rxed_divider);

            for (int i = 5; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("RID")) // Read energy offset
        {
            uint16_t indicator_divider_totx = current_meas_config.indicator_cps_divder;
            set_header("RID");
            tx_buffer[4] = indicator_divider_totx;
            tx_buffer[5] = indicator_divider_totx >> 8;
            for (int i = 6; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("SCE")) // Set click state
        {
            if (rx_buffer[4] == 0)
            {
                clicks_enable(0);
            }
            else
            {
                clicks_enable(1);
            }

            set_header("SCE");
            tx_buffer[4] = 1;

            for (int i = 5; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("RCE")) // Read click state
        {
            set_header("RCE");
            tx_buffer[4] = current_meas_config.click_enable;

            for (int i = 5; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        else if (compare_header("SBR")) // Set Baud Rate by Index
        {
            uint8_t requested_idx = rx_buffer[4];
            set_header("SBR");

            if (requested_idx < PRESET_BAUDRATE_COUNT)
            {
                tx_buffer[4] = 1; // ACK Success
                tx_buffer[5] = requested_idx;
                memset(&tx_buffer[6], 'X', 8);
                send_payload(16); // Transmit ACK at current baud rate

                // Wait until all 16 bytes physically leave the UART hardware FIFO
                uart_tx_wait_blocking(UART_PORT);

                // Small line stabilization pause
                busy_wait_ms(5);

                // Apply new baud rate
                uart_set_baudrate(UART_PORT, PRESET_BAUDRATES[requested_idx]);
            }
            else
            {
                tx_buffer[4] = 0; // NACK (Invalid Index)
                send_payload(16);
            }
        }
        else // Command not supported, return error 0xff
        {
            set_header("ERR");
            tx_buffer[4] = 0xff;
            for (int i = 5; i < 14; i++)
            {
                tx_buffer[i] = 'X';
            }
            tx_buffer[14] = tx_checksum(16);
            tx_buffer[15] = '\n';
            send_payload(16);
        }
        gpio_put(UART_ACT_LED, 0);
        rx_msg_ready = 0;
    }
}

uint8_t compare_header(const char *header)
{
    uint8_t ret = 0;
    for (uint8_t i = 1; i < strlen(header) + 1; i++)
    {
        if (rx_buffer[i] != header[i - 1])
        {
            return 0;
        }
        else
        {
            ret++;
        }
    }
    return ret;
}

uint8_t set_header(const char *header)
{
    tx_buffer[0] = '$';
    for (uint8_t i = 1; i < strlen(header) + 1; i++)
    {
        tx_buffer[i] = header[i - 1];
    }
    return 1;
}

uint8_t send_payload(uint16_t _size)
{
    busy_wait_ms(5);
    gpio_put(RS485_DIR_PIN, 1);
    uart_write_blocking(UART_PORT, tx_buffer, _size);
    uart_tx_wait_blocking(UART_PORT);
    gpio_put(RS485_DIR_PIN, 0);
    return 1;
}