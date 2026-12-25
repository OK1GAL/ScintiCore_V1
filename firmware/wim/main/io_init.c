#include "header.h"

static const char *TAG = "IO_INIT";

// Global handles for ADC and I2C if you need to reference them in other tasks
adc_oneshot_unit_handle_t adc1_handle = NULL;
i2c_master_bus_handle_t i2c_bus_handle = NULL;

// ==========================================
// 1. General Digital IO (LEDs, Buttons, Outputs)
// ==========================================
esp_err_t io_init_general_gpio(void)
{
    gpio_config_t io_conf = {};

    // --- Configure Outputs (Display PSU, Status LED) ---
    io_conf.intr_type = GPIO_INTR_DISABLE;
    io_conf.mode = GPIO_MODE_OUTPUT;
    io_conf.pin_bit_mask = (1ULL << STATUS_LED_PIN);
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
    io_conf.pull_up_en = GPIO_PULLUP_DISABLE;
    ESP_ERROR_CHECK(gpio_config(&io_conf));

    // --- Configure Inputs (Middle Button, USB Present, Pulse Sense) ---
    io_conf.mode = GPIO_MODE_INPUT;
    io_conf.pin_bit_mask = (1ULL << BTN_MID_PIN) | (1ULL << USB_V_PRESENT_PIN);
    
    // Enable internal pullup for the active-low button; adjust as per your hardware schematic
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
    io_conf.pull_up_en = GPIO_PULLUP_DISABLE;
    ESP_ERROR_CHECK(gpio_config(&io_conf));

    // Force outputs to a safe default low state
    gpio_set_level(STATUS_LED_PIN, 0);

    ESP_LOGI(TAG, "General GPIOs initialized successfully.");
    return ESP_OK;
}

// ==========================================
// 2. Power Management Signals (Latch & Rails)
// ==========================================
esp_err_t io_init_power_management(void)
{
    gpio_config_t io_conf = {};

    // --- Configure Power-On Pin & 5V Rail Switch ---
    io_conf.intr_type = GPIO_INTR_DISABLE;
    io_conf.mode = GPIO_MODE_OUTPUT;
    io_conf.pin_bit_mask = (1ULL << PON_PIN) | (1ULL << BB_5V_EN_PIN);
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
    io_conf.pull_up_en = GPIO_PULLUP_DISABLE;
    ESP_ERROR_CHECK(gpio_config(&io_conf));

    // Immediately latch Power ON high so the circuit stays running
    gpio_set_level(PON_PIN, 1); 
    // Keep 5V rail off by default until explicitly needed
    gpio_set_level(BB_5V_EN_PIN, 1);

    // --- Configure Power Good Sensing Inputs ---
    io_conf.mode = GPIO_MODE_INPUT;
    io_conf.pin_bit_mask = (1ULL << BB_3V3_PGOOD_PIN) | (1ULL << BB_5V_PGOOD_PIN);
    io_conf.pull_up_en = GPIO_PULLUP_DISABLE; // Usually externally pulled up by the hardware regulator
    ESP_ERROR_CHECK(gpio_config(&io_conf));

    ESP_LOGI(TAG, "Power management pins initialized.");
    return ESP_OK;
}

// ==========================================
// 3. I2C Initialization (v6.0 Component style)
// ==========================================
esp_err_t io_init_i2c_bus(void)
{
    i2c_master_bus_config_t bus_config = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = I2C_NUM_0,
        .sda_io_num = I2C_SDA_PIN,
        .scl_io_num = I2C_SCL_PIN,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true, // Set false if using external pullup resistors
    };

    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &i2c_bus_handle));
    ESP_LOGI(TAG, "I2C Master Bus initialized successfully.");
    return ESP_OK;
}


// ==========================================
// 5. Speaker PWM (LEDC Driver)
// ==========================================
esp_err_t io_init_speaker_pwm(void)
{
    // Configure the Timer
    ledc_timer_config_t ledc_timer = {
        .speed_mode       = LEDC_LOW_SPEED_MODE,
        .timer_num        = LEDC_TIMER_0,
        .duty_resolution  = LEDC_TIMER_10_BIT,
        .freq_hz          = 2000,  // 2 kHz default audible beep frequency
        .clk_cfg          = LEDC_AUTO_CLK
    };
    ESP_ERROR_CHECK(ledc_timer_config(&ledc_timer));

    // Configure the PWM Channel mapped to SPEAKER_PIN
    ledc_channel_config_t ledc_channel = {
        .speed_mode     = LEDC_LOW_SPEED_MODE,
        .channel        = LEDC_CHANNEL_0,
        .timer_sel      = LEDC_TIMER_0,
        .intr_type      = LEDC_INTR_DISABLE,
        .gpio_num       = SPEAKER_PIN,
        .duty           = 0, // 0% duty cycle = silent initially
        .hpoint         = 0
    };
    ESP_ERROR_CHECK(ledc_channel_config(&ledc_channel));

    ESP_LOGI(TAG, "Speaker PWM initialized on GPIO 23.");
    return ESP_OK;
}