#include "header.h"

// Translates old macro into native ESP logging mapped to a "DETECTOR" tag
#define ESP_UTILS_LOGW(format, ...) ESP_LOGW("DETECTOR", format, ##__VA_ARGS__)

const int uart_buffer_size = (1024 * 2);
QueueHandle_t uart_queue;

const detector_config_t default_det_conf = {
    .buzzer = 0,
    .vibrator = 0,
    .en_mult = 1,
    .en_offset = 0,
    .temp = 0,
    .bias = 0,
    .type = 0,
    .indicator_divider = 10};

detector_config_t current_det_conf = default_det_conf;

detector_log_measurements_t detector_log_measurements = {0};

uint32_t histogram[4096];
uint16_t CPS = 0;
float equivalent_dose_usvh = 0;
float detector_temperature = 0;
uint16_t last200cps[200];

double live_total_dose = 0.0;

uint8_t tx_buffer[32];
uint8_t rx_buffer[550];

static TickType_t last_detector_rx_tick = 0;

const char *detector_type_enum[] = {
    "Undefined",
    "Custom",
    "AFBR + LYSO",
    "AFBR + CsI",
    "MicroFC + CsI"};

void DetectorInit()
{
    // 1. Install driver with sufficient buffer
    ESP_ERROR_CHECK(uart_driver_install(DETECTOR_UART, uart_buffer_size, uart_buffer_size, 10, &uart_queue, 0));

    uart_config_t uart_config = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT, // Added for explicit modern ESP-IDF compliance
    };

    // 2. Configure UART parameters
    ESP_ERROR_CHECK(uart_param_config(DETECTOR_UART, &uart_config));

    // 3. Set Pins: Only TX and RX are mapped. RTS and CTS are set to -1 (unused)
    ESP_ERROR_CHECK(uart_set_pin(DETECTOR_UART,
                                 DETECTOR_TX_PIN,
                                 DETECTOR_RX_PIN,
                                 UART_PIN_NO_CHANGE, // RTS not used (-1)
                                 UART_PIN_NO_CHANGE  // CTS not used (-1)
                                 ));

    // 4. Set Normal UART Mode
    ESP_ERROR_CHECK(uart_set_mode(DETECTOR_UART, UART_MODE_UART));

    // Enable pullup on the actual RX pin configuration definition you are using
    ESP_ERROR_CHECK(gpio_pullup_en(DETECTOR_RX_PIN));
    
}

uint8_t tx_checksum(uint16_t size)
{
    uint8_t checksum = 0;
    for (int i = 0; i < size; i++)
    {
        checksum += tx_buffer[i];
    }
    return checksum;
}

// Function to be called by your UI/Header
int get_detector_status()
{
    // Check if we have heard from the detector in the last 2 seconds
    if ((xTaskGetTickCount() - last_detector_rx_tick) < pdMS_TO_TICKS(2000))
    {
        return 1; // Connected (Green)
    }
    return 0; // Disconnected (Red)
}

// Internal helper to update heartbeat
static void update_detector_heartbeat(int success)
{
    if (success)
    {
        last_detector_rx_tick = xTaskGetTickCount();
    }
}

void process_detector_data(float current_usvh)
{
    // Each second, we add 1/3600th of the hourly rate
    live_total_dose += (double)current_usvh / 3600.0;
}

uint16_t DetectorReadCPS()
{
    uart_flush_input(DETECTOR_UART);

    set_header("RCS");
    for (int i = 4; i < 14; i++)
    {
        tx_buffer[i] = 'X';
    }
    tx_buffer[14] = tx_checksum(16);
    tx_buffer[15] = '\n';
    transmit_buffer(16);
    if (uart_read_bytes(DETECTOR_UART, rx_buffer, 16, pdMS_TO_TICKS(100)))
    {
        uint16_t _cps = 0;
        if (sipm_rx_compare_command("$RCS"))
        {
            _cps = rx_buffer[4] + (rx_buffer[5] << 8);
        }
        else
        {
            ESP_UTILS_LOGW("Incorect response from detector!");
            for (int i = 0; i < 16; i++)
            {
                printf("%X,", rx_buffer[i]);
            }
            printf("\n\r");

            return 0;
        }
        for (int i = 0; i < 199; i++)
        {
            last200cps[i] = last200cps[i + 1];
        }
        last200cps[199] = _cps;

        return _cps;
    }
    else
    {
        ESP_UTILS_LOGW("Detector didn't respond in time, check connection!");
        return 0;
    }
    ESP_UTILS_LOGW("Detector didn't respond in time, check connection!");
    return 0;
}

uint16_t DetectorReadHistogramFast(uint8_t _blocknum)
{
    uart_flush_input(DETECTOR_UART);
    set_header("RHB");
    tx_buffer[4] = _blocknum;
    memset(&tx_buffer[5], 'X', 9);
    tx_buffer[14] = tx_checksum(16);
    tx_buffer[15] = '\n';

    // 2. Transmit
    transmit_buffer(16);

    // 3. Read with a tighter timeout
    // Instead of 300ms, use a calculated timeout based on baud rate + detector latency
    int len = uart_read_bytes(DETECTOR_UART, rx_buffer, 518, pdMS_TO_TICKS(50));

    if (len >= 5)
    {
        if (rx_buffer[0] == '$' && rx_buffer[1] == 'R' && rx_buffer[2] == 'H' && rx_buffer[3] == 'B')
        {
            // Speed up: Direct pointer access
            uint32_t *src = (uint32_t *)&rx_buffer[4];
            uint32_t *dest = &histogram[_blocknum * 128];

            // This is significantly faster than a manual shifting loop
            memcpy(dest, src, 128 * sizeof(uint32_t));

            return 1;
        }
    }
    else
    {
        ESP_UTILS_LOGW("Detector didn't respond in time, check connection!");
        return 0;
    }
    ESP_UTILS_LOGW("Detector didn't respond in time, check connection!");
    return 0;
}

uint8_t lastHistBlock = 0;
void ReadNextHistogramBlock(uint8_t _maxblock)
{
    if (_maxblock > 31)
    {
        _maxblock = 31;
    }

    lastHistBlock++;
    if (lastHistBlock > _maxblock)
    {
        lastHistBlock = 0;
    }
    DetectorReadHistogramFast(lastHistBlock);
}

uint8_t DetectorClearHistogram()
{
    uart_flush_input(DETECTOR_UART);
    set_header("SCH");
    for (int i = 4; i < 14; i++)
    {
        tx_buffer[i] = 'X';
    }
    tx_buffer[14] = tx_checksum(16);
    tx_buffer[15] = '\n';
    transmit_buffer(16);
    if (uart_read_bytes(DETECTOR_UART, rx_buffer, 16, 300 / portTICK_PERIOD_MS))
    {
        if (sipm_rx_compare_command("$SCH"))
        {
            return 1;
        }
        else
        {
            ESP_UTILS_LOGW("Incorect response from detector!");
            for (int i = 0; i < 16; i++)
            {
                printf("%X,", rx_buffer[i]);
            }
            printf("\n\r");

            return 0;
        }
        return 0;
    }
    else
    {
        ESP_UTILS_LOGW("Detector didn't respond in time, check connection!");
        return 0;
    }
    ESP_UTILS_LOGW("Detector didn't respond in time, check connection!");
    return 0;
}

uint8_t DetectorSetPeripheral(uint8_t _phymask, uint8_t _state)
{
    uart_flush_input(DETECTOR_UART);
    set_header("SPS");
    for (int i = 4; i < 14; i++)
    {
        tx_buffer[i] = 'X';
    }
    if (_phymask & DETECTOR_VIBRATOR_MASK)
    {
        tx_buffer[9] = 1;
        if (_state)
        {
            tx_buffer[4] = 1;
        }
        else
        {
            tx_buffer[4] = 0;
        }
    }
    else
    {
        tx_buffer[9] = 0;
        tx_buffer[4] = 0;
    }

    if (_phymask & DETECTOR_BUZZER_MASK)
    {
        tx_buffer[10] = 1;
        if (_state)
        {
            tx_buffer[5] = 1;
        }
        else
        {
            tx_buffer[5] = 0;
        }
    }
    else
    {
        tx_buffer[10] = 0;
        tx_buffer[5] = 0;
    }

    tx_buffer[14] = tx_checksum(16);
    tx_buffer[15] = '\n';
    transmit_buffer(16);
    if (uart_read_bytes(DETECTOR_UART, rx_buffer, 16, 300 / portTICK_PERIOD_MS))
    {
        if (sipm_rx_compare_command("$SPS"))
        {
            if (!rx_buffer[4])
            {
                ESP_UTILS_LOGW("Setting detector peripheral failed.");
            }

            return rx_buffer[4];
        }
        else
        {
            ESP_UTILS_LOGW("Incorect response from detector!");
            for (int i = 0; i < 16; i++)
            {
                printf("%X,", rx_buffer[i]);
            }
            printf("\n\r");

            return 0;
        }
        return 0;
    }
    else
    {
        ESP_UTILS_LOGW("Detector didn't respond in time, check connection!");
        return 0;
    }
    ESP_UTILS_LOGW("Detector didn't respond in time, check connection!");
    return 0;
}

float DetectorReadTemp()
{
    uart_flush_input(DETECTOR_UART);
    set_header("RDT");
    memset(&tx_buffer[4], 'X', 10);

    tx_buffer[14] = tx_checksum(16);
    tx_buffer[15] = '\n';
    transmit_buffer(16);
    if (uart_read_bytes(DETECTOR_UART, rx_buffer, 16, 300 / portTICK_PERIOD_MS))
    {
        if (rx_buffer[0] == '$' && rx_buffer[1] == 'R' && rx_buffer[2] == 'D' && rx_buffer[3] == 'T')
        {
            int32_t raw_val;
            memcpy(&raw_val, &rx_buffer[4], sizeof(int32_t));
            return (raw_val - 2147483647L) / 1000.0f;
        }
        else
        {
            ESP_UTILS_LOGW("Incorect response from detector!");
            for (int i = 0; i < 16; i++)
            {
                printf("%X,", rx_buffer[i]);
            }
            printf("\n\r");

            return 0;
        }
        return 0;
    }
    else
    {
        ESP_UTILS_LOGW("Detector didn't respond in time, check connection!");
        return 0;
    }
    ESP_UTILS_LOGW("Detector didn't respond in time, check connection!");
    return 0;
}

#define DETECTOR_SET_BIAS_REQ 0x1
#define DETECTOR_MEASURED_BIAS_REQ 0x2

float DetectorReadBias(uint8_t _set_measured)
{
    uart_flush_input(DETECTOR_UART);
    set_header("RBV");
    for (int i = 4; i < 14; i++)
    {
        tx_buffer[i] = 'X';
    }
    if (_set_measured == DETECTOR_SET_BIAS_REQ)
    {
        /* code */
    }

    tx_buffer[14] = tx_checksum(16);
    tx_buffer[15] = '\n';
    transmit_buffer(16);
    if (uart_read_bytes(DETECTOR_UART, rx_buffer, 16, 300 / portTICK_PERIOD_MS))
    {
        if (sipm_rx_compare_command("$RDT"))
        {
            return ((rx_buffer[4] + (rx_buffer[5] << 8) + (rx_buffer[6] << 16) + (rx_buffer[7] << 24)) - 0x7fffffff) / 1000.f;
        }
        else
        {
            ESP_UTILS_LOGW("Incorect response from detector!");
            for (int i = 0; i < 16; i++)
            {
                printf("%X,", rx_buffer[i]);
            }
            printf("\n\r");

            return 0;
        }
        return 0;
    }
    else
    {
        ESP_UTILS_LOGW("Detector didn't respond in time, check connection!");
        return 0;
    }
    ESP_UTILS_LOGW("Detector didn't respond in time, check connection!");
    return 0;
}

// returns 0 on error, else returns result+1
uint8_t DetectorReadPeripheral(uint8_t _phymask)
{
    uart_flush_input(DETECTOR_UART);
    tx_buffer[0] = '$';
    tx_buffer[1] = 'R';
    tx_buffer[2] = 'P';
    tx_buffer[3] = 'S';
    for (int i = 4; i < 14; i++)
    {
        tx_buffer[i] = 'X';
    }

    tx_buffer[14] = tx_checksum(16);
    tx_buffer[15] = '\n';
    transmit_buffer(16);
    if (uart_read_bytes(DETECTOR_UART, rx_buffer, 16, 300 / portTICK_PERIOD_MS))
    {
        if (sipm_rx_compare_command("$RPS"))
        {
            if (_phymask == DETECTOR_VIBRATOR_MASK)
            {
                return tx_buffer[4] + 1;
            }
            else if (_phymask == DETECTOR_BUZZER_MASK)
            {
                return tx_buffer[5] + 1;
            }
            else
            {
                return 0;
            }
        }
        else
        {
            ESP_UTILS_LOGW("Incorect response from detector!");
            for (int i = 0; i < 16; i++)
            {
                printf("%X,", rx_buffer[i]);
            }
            printf("\n\r");

            return 0;
        }
        return 0;
    }
    else
    {
        ESP_UTILS_LOGW("Detector didn't respond in time, check connection!");
        return 0;
    }
    ESP_UTILS_LOGW("Detector didn't respond in time, check connection!");
    return 0;
}

float DetectorReadEquivalentDose()
{
    uart_flush_input(DETECTOR_UART);
    set_header("RDS");
    for (int i = 4; i < 14; i++)
    {
        tx_buffer[i] = 'X';
    }

    tx_buffer[14] = tx_checksum(16);
    tx_buffer[15] = '\n';
    transmit_buffer(16);
    if (uart_read_bytes(DETECTOR_UART, rx_buffer, 16, pdMS_TO_TICKS(300)))
    {
        if (sipm_rx_compare_command("$RDS"))
        {
            float_converter_t converter;
            converter.b[0] = rx_buffer[4];
            converter.b[1] = rx_buffer[5];
            converter.b[2] = rx_buffer[6];
            converter.b[3] = rx_buffer[7];

            return converter.f;
        }
        else
        {
            ESP_LOGW("DETECTOR", "Incorrect response header for RDS!");
            return 0.0f;
        }
    }
    else
    {
        ESP_LOGW("DETECTOR", "RDS timeout, check connection!");
        return 0.0f;
    }
}

/**
 * @brief Sets the energy multiplier on the detector.
 * @param multiplier The float multiplier to set.
 */
uint8_t DetectorSetEnergyMultiplier(float multiplier)
{
    uart_flush_input(DETECTOR_UART);
    set_header("SEM");

    // Convert float to fixed-point (multiplier * 1000) as per RP2040 logic
    uint32_t val = (uint32_t)(multiplier * 1000.f);

    tx_buffer[4] = (uint8_t)(val & 0xFF);
    tx_buffer[5] = (uint8_t)((val >> 8) & 0xFF);
    tx_buffer[6] = (uint8_t)((val >> 16) & 0xFF);
    tx_buffer[7] = (uint8_t)((val >> 24) & 0xFF);

    // Fill remaining buffer with 'X'
    memset(&tx_buffer[8], 'X', 6);

    tx_buffer[14] = tx_checksum(16);
    tx_buffer[15] = '\n';

    transmit_buffer(16);

    if (uart_read_bytes(DETECTOR_UART, rx_buffer, 16, pdMS_TO_TICKS(300)))
    {
        return (sipm_rx_compare_command("$SEM") && rx_buffer[4] == 1);
    }
    return 0;
}

/**
 * @brief Reads the energy multiplier from the detector.
 */
float DetectorReadEnergyMultiplier()
{
    uart_flush_input(DETECTOR_UART);
    set_header("REM");
    memset(&tx_buffer[4], 'X', 10);

    tx_buffer[14] = tx_checksum(16);
    tx_buffer[15] = '\n';

    transmit_buffer(16);

    if (uart_read_bytes(DETECTOR_UART, rx_buffer, 16, pdMS_TO_TICKS(300)))
    {
        if (sipm_rx_compare_command("$REM"))
        {
            uint32_t val = rx_buffer[4] | (rx_buffer[5] << 8) | (rx_buffer[6] << 16) | (rx_buffer[7] << 24);
            return (float)val / 1000.f;
        }
    }
    return -1.0f; // Return indicator for failure
}

/**
 * @brief Sets the energy offset on the detector.
 */
uint8_t DetectorSetEnergyOffset(uint16_t offset)
{
    uart_flush_input(DETECTOR_UART);
    set_header("SEO");

    tx_buffer[4] = (uint8_t)(offset & 0xFF);
    tx_buffer[5] = (uint8_t)((offset >> 8) & 0xFF);
    memset(&tx_buffer[6], 'X', 8);

    tx_buffer[14] = tx_checksum(16);
    tx_buffer[15] = '\n';

    transmit_buffer(16);

    if (uart_read_bytes(DETECTOR_UART, rx_buffer, 16, pdMS_TO_TICKS(300)))
    {
        return (sipm_rx_compare_command("$SEO") && rx_buffer[4] == 1);
    }
    return 0;
}

/**
 * @brief Reads the energy offset from the detector.
 */
uint16_t DetectorReadEnergyOffset()
{
    uart_flush_input(DETECTOR_UART);
    set_header("REO");
    memset(&tx_buffer[4], 'X', 10);

    tx_buffer[14] = tx_checksum(16);
    tx_buffer[15] = '\n';

    transmit_buffer(16);

    if (uart_read_bytes(DETECTOR_UART, rx_buffer, 16, pdMS_TO_TICKS(300)))
    {
        if (sipm_rx_compare_command("$REO"))
        {
            return (uint16_t)(rx_buffer[4] | (rx_buffer[5] << 8));
        }
    }
    return 0xFFFF; // Return indicator for failure
}

/**
 * @brief Reads the detector type from the RP2040 module.
 * @return The detector type byte, or 0xFF on failure.
 */
uint8_t DetectorReadType()
{
    uart_flush_input(DETECTOR_UART);
    set_header("RST");
    memset(&tx_buffer[4], 'X', 10);

    tx_buffer[14] = tx_checksum(16);
    tx_buffer[15] = '\n';
    transmit_buffer(16);

    if (uart_read_bytes(DETECTOR_UART, rx_buffer, 16, pdMS_TO_TICKS(300)))
    {
        if (sipm_rx_compare_command("$RST"))
        {
            return rx_buffer[4];
        }
        else
        {
            ESP_LOGW("DETECTOR", "Incorrect response header for RST!");
        }
    }
    else
    {
        ESP_LOGW("DETECTOR", "RST timeout, check connection!");
    }
    return 0xFF; // Error indicator
}

/**
 * @brief Reads the click enable state from the RP2040 module.
 * @return The click enable status, or 0xFF on failure.
 */
uint8_t DetectorReadClickEnable()
{
    uart_flush_input(DETECTOR_UART);
    set_header("RCE");
    memset(&tx_buffer[4], 'X', 10);

    tx_buffer[14] = tx_checksum(16);
    tx_buffer[15] = '\n';
    transmit_buffer(16);

    if (uart_read_bytes(DETECTOR_UART, rx_buffer, 16, pdMS_TO_TICKS(300)))
    {
        if (sipm_rx_compare_command("$RCE"))
        {
            return rx_buffer[4];
        }
        else
        {
            ESP_LOGW("DETECTOR", "Incorrect response header for RCE!");
        }
    }
    else
    {
        ESP_LOGW("DETECTOR", "RCE timeout, check connection!");
    }
    return 0xFF; // Error indicator
}

/**
 * @brief Sets the click enable state from the RP2040 module.
 * @return The click enable setting status, or 0xFF on failure.
 */
uint8_t DetectorSetClickEnable(uint8_t en)
{
    uart_flush_input(DETECTOR_UART);
    set_header("SCE");
    if (en)
    {
        tx_buffer[4] = 1;
    }
    else
    {
        tx_buffer[4] = 0;
    }
    
    memset(&tx_buffer[5], 'X', 10);

    tx_buffer[14] = tx_checksum(16);
    tx_buffer[15] = '\n';
    transmit_buffer(16);

    if (uart_read_bytes(DETECTOR_UART, rx_buffer, 16, pdMS_TO_TICKS(300)))
    {
        if (sipm_rx_compare_command("$SCE"))
        {
            return rx_buffer[4];
        }
        else
        {
            ESP_LOGW("DETECTOR", "Incorrect response header for SCE!");
        }
    }
    else
    {
        ESP_LOGW("DETECTOR", "SCE timeout, check connection!");
    }
    return 0xFF; // Error indicator
}

/**
 * @brief Sets the Indicator pulse divider.
 */
uint8_t DetectorSetIndicatorDivider(uint16_t divider)
{
    uart_flush_input(DETECTOR_UART);
    set_header("SID");

    tx_buffer[4] = (uint8_t)(divider & 0xFF);
    tx_buffer[5] = (uint8_t)((divider >> 8) & 0xFF);
    memset(&tx_buffer[6], 'X', 8);

    tx_buffer[14] = tx_checksum(16);
    tx_buffer[15] = '\n';

    transmit_buffer(16);

    if (uart_read_bytes(DETECTOR_UART, rx_buffer, 16, pdMS_TO_TICKS(300)))
    {
        return (sipm_rx_compare_command("$SID") && rx_buffer[4] == 1);
    }
    return 0;
}

/**
 * @brief Reads the energy offset from the detector.
 */
uint16_t DetectorReadIndicatorDivider()
{
    uart_flush_input(DETECTOR_UART);
    set_header("RID");
    memset(&tx_buffer[4], 'X', 10);

    tx_buffer[14] = tx_checksum(16);
    tx_buffer[15] = '\n';

    transmit_buffer(16);

    if (uart_read_bytes(DETECTOR_UART, rx_buffer, 16, pdMS_TO_TICKS(300)))
    {
        if (sipm_rx_compare_command("$RID"))
        {
            return (uint16_t)(rx_buffer[4] | (rx_buffer[5] << 8));
        }
    }
    return 0xFFFF; // Return indicator for failure
}

static const uint32_t ESP_PRESET_BAUDRATES[] = {
    9600,
    57600,
    115200,
    921600,
    2000000
};

esp_err_t Detector_SetPresetBaud(det_baud_idx_t baud_idx)
{
    if (baud_idx >= (sizeof(ESP_PRESET_BAUDRATES) / sizeof(ESP_PRESET_BAUDRATES[0]))) {
        ESP_UTILS_LOGW("SBR: bad arguments!");
        return ESP_ERR_INVALID_ARG;
    }


    // 1. Build 16-byte $SBR command packet
    tx_buffer[0] = '$'; tx_buffer[1] = 'S'; tx_buffer[2] = 'B'; tx_buffer[3] = 'R';
    tx_buffer[4] = (uint8_t)baud_idx;
    memset(&tx_buffer[5], 'X', 9);

    tx_buffer[14] = tx_checksum(16);
    tx_buffer[15] = '\n';

    transmit_buffer(16);


    // 3. Wait for RP2040 confirmation
    int len = uart_read_bytes(DETECTOR_UART, rx_buffer, 16, pdMS_TO_TICKS(200));
    if (len != 16 || rx_buffer[4] != 1) {
        ESP_UTILS_LOGW("SBR: bad response!");
        return ESP_FAIL; // RP2040 rejected or timed out
    }

    // 4. Wait for local TX completion and purge input noise
    uart_wait_tx_done(DETECTOR_UART, pdMS_TO_TICKS(50));
    vTaskDelay(pdMS_TO_TICKS(10));
    uart_flush_input(DETECTOR_UART);

    // 5. Switch ESP32-C6 to the target baud rate
    ESP_UTILS_LOGW("SBR: Updating baud rate.");
    return uart_set_baudrate(DETECTOR_UART, ESP_PRESET_BAUDRATES[baud_idx]);
}

// if command doesn't match it returns 0, otherwise it returns number of valid characters
uint8_t sipm_rx_compare_command(const char *command)
{
    uint8_t ret = 0;
    for (uint8_t i = 0; i < strlen(command); i++)
    {
        if (rx_buffer[i] != command[i])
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

void transmit_buffer(uint16_t size)
{
    uart_write_bytes(DETECTOR_UART, tx_buffer, size);
}

uint8_t clear_request = 0;
void DetectorRequestClearHistogram()
{
    clear_request = 1;
}

uint8_t det_conf_refresh_request = 0;
void DetectorRequestReadConfig()
{
    det_conf_refresh_request = 1;
}

uint8_t det_en_mult_off_update_request = 0;
float en_mult_update = 0;
int en_off_update;
void DetectorRequestWriteEnMultOffset(float _en_mult_update, int _en_off_update)
{
    en_mult_update = _en_mult_update;
    en_off_update = _en_off_update;
    det_en_mult_off_update_request = 1;
}

uint8_t indicator_divider_update_request = 0;
uint16_t indicator_divider_update = 0;
void DetectorRequestWriteIndicatorDivider(uint16_t divider)
{
    indicator_divider_update = divider;
    indicator_divider_update_request = 1;
}

uint8_t stateswitch = 0;
void detector_refresh_task(void *pvParameters)
{
    //Detector_SetPresetBaud(DET_BAUD_115200);
    xSemaphoreTake(click_enable_semaphore, 10000);
    DetectorSetClickEnable(1);
    uint32_t _taskCounter = 0;
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xFrequency = pdMS_TO_TICKS(500);

    while (1)
    {
        _taskCounter++;
        int success = 0;

        if (_taskCounter % 10 == 0)
        {
            current_det_conf.type = DetectorReadType();
        }

        if (_taskCounter % 2 == 0)
        {
            detector_log_measurements.is_measuring = 1;
            // If DetectorReadCPS returns > 0, we consider it a success
            // Note: If radiation is 0, it still returns a valid packet header
            CPS = DetectorReadCPS();
            equivalent_dose_usvh = DetectorReadEquivalentDose();
            detector_temperature = DetectorReadTemp();

            current_det_conf.en_mult = DetectorReadEnergyMultiplier();
            current_det_conf.en_offset = DetectorReadEnergyOffset();
            current_det_conf.indicator_divider = DetectorReadIndicatorDivider();

            current_det_conf.temp = detector_temperature;

            detector_log_measurements.sum_CPS += CPS;
            detector_log_measurements.sum_equivalent_dose += equivalent_dose_usvh;
            detector_log_measurements.sum_temperature += detector_temperature;
            detector_log_measurements.num_of_samples++;
            detector_log_measurements.is_measuring = 0;

            process_detector_data(equivalent_dose_usvh);

            // Logic: if we got any valid data back, update heartbeat
            // You can refine this by checking if the UART read actually succeeded inside the functions
            if (CPS != 0 || detector_temperature != 0)
                success = 1;
        }
        else
        {
            success = DetectorReadHistogramFast(lastHistBlock);
            lastHistBlock++;
            if (lastHistBlock > 31)
                lastHistBlock = 0;
        }

        if (success)
        {
            update_detector_heartbeat(1);
        }

        if (clear_request)
        {
            if (DetectorClearHistogram())
                update_detector_heartbeat(1);
            clear_request = 0;
        }

        if (det_en_mult_off_update_request)
        {
            current_det_conf.en_mult = en_mult_update;
            current_det_conf.en_offset = en_off_update;
            DetectorSetEnergyOffset(en_off_update);
            DetectorSetEnergyMultiplier(en_mult_update);
            det_en_mult_off_update_request = 0;
        }

        if (indicator_divider_update_request)
        {
            current_det_conf.indicator_divider = indicator_divider_update;
            DetectorSetIndicatorDivider(indicator_divider_update);
            indicator_divider_update_request = 0;
        }

        xTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}