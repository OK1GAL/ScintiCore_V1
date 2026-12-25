#include "header.h"

static const char *TAG = "SH1107";

static esp_err_t WriteCommand(SH1107_Handle_t *dev, uint8_t cmd)
{
    uint8_t tx_data[2] = {0x00, cmd};
    // Pass 50ms directly as a literal integer timeout
    return i2c_master_transmit(dev->i2c_dev, tx_data, sizeof(tx_data), 50);
}

esp_err_t SH1107_Init(SH1107_Handle_t *dev)
{
    if (!dev || !dev->i2c_dev)
    {
        ESP_LOGE(TAG, "Invalid device handle configuration");
        return ESP_ERR_INVALID_ARG;
    }

    // Configure VDISP Power GPIO
    gpio_config_t io_conf = {
        .intr_type = GPIO_INTR_DISABLE,
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = (1ULL << dev->en_pin),
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_DISABLE
    };
    gpio_config(&io_conf);

    // 1. Hardware Power Sequencing
    gpio_set_level(dev->en_pin, 1);
    vTaskDelay(pdMS_TO_TICKS(100)); // Let the power rails stabilize

    // Software Reset
    esp_err_t ret = WriteCommand(dev, 0xE2); 
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "OLED did not ACK! Check I2C Address or Pull-ups: %s", esp_err_to_name(ret));
        return ret;
    }
    vTaskDelay(pdMS_TO_TICKS(20));

    // 2. Control Initialization sequence for 128x64
    WriteCommand(dev, 0xAE); // Display OFF
    WriteCommand(dev, 0xDC); // Set Display Start Line
    WriteCommand(dev, 0x00);
    
    WriteCommand(dev, 0x81); // Contrast configuration
    WriteCommand(dev, 0x60);
    
    WriteCommand(dev, 0xA0); // Seg Remap (Column 0 mapped to SEG0)
    WriteCommand(dev, 0xC0); // COM Scan Direction (Normal)
    
    /* ========================================================================
       128x64 GEOMETRY FIX: Set Multiplex Ratio to 64 lines (0x3F)
       ======================================================================== */
    WriteCommand(dev, 0xA8); 
    WriteCommand(dev, 0x3F); // 64 multiplexed lines change

    /* ========================================================================
       CRITICAL: Display Offset. For 128x64 screens, the active window is 
       often shifted inside the 128x128 RAM matrix. If dev->offset is 0 
       and your screen stays blank, change dev->offset to 0x60 (96) in app_main.
       ======================================================================== */
    WriteCommand(dev, 0xD3); 
    WriteCommand(dev, dev->offset); 

    WriteCommand(dev, 0xD5); // Internal Clock divider
    WriteCommand(dev, 0x51);
    WriteCommand(dev, 0xD9); // Pre-charge timing
    WriteCommand(dev, 0x22);
    WriteCommand(dev, 0xDB); // VCOM Deselect voltage
    WriteCommand(dev, 0x35);

    /* ========================================================================
       CHARGE PUMP FIX: Turn on internal DC-DC converter
       ======================================================================== */
    WriteCommand(dev, 0xAD); // DC-DC control command
    WriteCommand(dev, 0x8B); // Enable internal charge pump switch

    WriteCommand(dev, 0xA4); // Entire display ON (Resume from RAM mapping)
    WriteCommand(dev, 0xA6); // Normal mode (non-inverted profile)
    WriteCommand(dev, 0xAF); // Active Display ON

    SH1107_Clear(dev);
    SH1107_Update(dev);
    
    ESP_LOGI(TAG, "SH1107 128x64 initialized successfully.");
    return ESP_OK;
}

void SH_set_VDISP_power(SH1107_Handle_t *dev, bool power_state)
{
    if (!dev)
        return;
    gpio_set_level(dev->en_pin, power_state ? 1 : 0);
}

void SH1107_Clear(SH1107_Handle_t *dev)
{
    if (dev && dev->buffer)
    {
        memset(dev->buffer, 0, dev->bufferSize);
    }
}

void SH1107_DrawPixel(SH1107_Handle_t *dev, uint8_t x, uint8_t y, bool color)
{
    if (!dev || !dev->buffer || x >= dev->width || y >= dev->height)
        return;

    uint8_t phys_x, phys_y;

    if (dev->rotation == SH1107_ROT_90)
    {
        // Logical X/Y -> Physical Mapping (FPC orientation on the left)
        phys_x = y;
        phys_y = (dev->width - 1) - x;
    }
    else
    {
        phys_x = x;
        phys_y = y;
    }

    // Page addressing structure mapping (8 pixels stacked vertically per byte allocation)
    uint16_t index = phys_x + (phys_y / 8) * 128;

    if (index >= dev->bufferSize)
        return;

    if (color)
    {
        dev->buffer[index] |= (1 << (phys_y % 8));
    }
    else
    {
        dev->buffer[index] &= ~(1 << (phys_y % 8));
    }
}

void SH1107_Update(SH1107_Handle_t *dev) {
    if (!dev || !dev->buffer || !dev->i2c_dev) return;

    // Dynamically calculate page counts and payload widths based on rotation states
    uint8_t num_pages = (dev->rotation == SH1107_ROT_90) ? 16 : (dev->height / 8);
    uint8_t phys_width = (dev->rotation == SH1107_ROT_90) ? 64 : 128;

    // ESP-IDF handles data streams by prepending the command flag (0x40) 
    // inside a unified transmission array payload block
    uint8_t tx_temp_buf[129];
    tx_temp_buf[0] = 0x40; 

    for (uint8_t i = 0; i < num_pages; i++) {
        WriteCommand(dev, 0xB0 + i); // Set page address targeting block
        WriteCommand(dev, 0x00);     // Set lower column address
        WriteCommand(dev, 0x10);     // Set higher column address
        
        // Copy segment slices out using a strict 128-byte offset stride spacing
        memcpy(&tx_temp_buf[1], &dev->buffer[128 * i], phys_width);

        // Send payload out over the wire
        esp_err_t ret = i2c_master_transmit(dev->i2c_dev, tx_temp_buf, phys_width + 1, 100);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "I2C Page Transmit Failed at page index %d: %s", i, esp_err_to_name(ret));
            break;
        }
    }
}

void SH1107_SoftwareSleep(SH1107_Handle_t *dev)
{
    if (!dev || !dev->i2c_dev)
        return;

    WriteCommand(dev, 0xAE); // Force segments high-Z
    WriteCommand(dev, 0xAD); // Select charge pump register configuration
    WriteCommand(dev, 0x8A); // internal DC-DC converter off
}

void SH1107_SoftwareWakeup(SH1107_Handle_t *dev)
{
    if (!dev || !dev->i2c_dev)
        return;

    WriteCommand(dev, 0xAD); // Select charge pump register configuration
    WriteCommand(dev, 0x8B); // internal DC-DC converter enabled
    WriteCommand(dev, 0xAF); // Resume standard scanline emission

    SH1107_Update(dev);
}