#include "header.h"
#include "esp_sleep.h"

static const char *TAG = "POWER_MGMT";

#define ADC_VREF_VOLTAGE 3.30f        // ADC full scale voltage (Assuming 11dB/12dB attenuation)
#define ADC_MAX_DIGITAL_VALUE 4095.0f // 12-bit ADC maximum resolution scaling

#define BATTERY_DIVIDER_RATIO 1.454545f

// Private tracking pointers and variables
static SH1107_Handle_t *p_pm_disp_dev = NULL;
static PM_State_t current_power_state = PM_STATE_OFF;

static uint32_t last_activity_tick = 0;
static uint32_t timeout_threshold_ms = 0;

// Hardware tracking links from configuration
static gpio_num_t s_pon_pin = PON_PIN;
static adc_oneshot_unit_handle_t s_adc_handle = NULL;
static adc_channel_t s_adc_channel;

// Non-blocking shutdown sequence variables
static uint32_t shutdown_start_tick = 0;
static uint32_t shutdown_duration_ms = 3000;

static adc_cali_handle_t s_adc_cali_handle = NULL;
static bool s_cali_enabled = false;

power_status_t current_power_status;

typedef struct
{
    float voltage;
    uint8_t percentage;
} Battery_Curve_Point_t;

#define NUM_CURVE_POINTS 10
static const Battery_Curve_Point_t battery_table[NUM_CURVE_POINTS] = {
    {4.20f, 100}, {4.10f, 90}, {3.97f, 80}, {3.87f, 60}, {3.79f, 40}, {3.75f, 30}, {3.70f, 20}, {3.60f, 10}, {3.30f, 5}, {3.00f, 0}};

void power_management_task(void *pvParameters)
{

    while (1)
    {

        // Periodic Update (Every 5s)
        static uint32_t last_check = 0;
        if (xTaskGetTickCount() - last_check >= pdMS_TO_TICKS(1000))
        {

            last_check = xTaskGetTickCount();
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

// Internal helper to pull current uptime clock ticks in milliseconds
static uint32_t get_tick_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

// On WIM v2 the USB-C input is ORed straight onto +VDD (Q2), bypassing the
// TPS22917 load switch that PON controls. While USB is plugged in, releasing PON
// therefore cannot remove power, and plugging USB in boots the ESP32 on its own.
// To make the device behave as "off" in that case we enter deep sleep with all
// switchable rails disabled, and wake only from the power button.

static bool usb_vbus_present(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << USB_V_PRESENT_PIN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE};
    gpio_config(&io_conf);
    return gpio_get_level(USB_V_PRESENT_PIN) != 0;
}

void PM_EnterSoftOff(void)
{
    ESP_LOGW(TAG, "USB keeps VDD alive - entering soft-off (deep sleep)");

    static const gpio_num_t off_pins[] = {PON_PIN, BB_5V_EN_PIN, DISP_PSU_EN_PIN, STATUS_LED_PIN};

    // Drive every switchable rail / indicator low and hold it through deep sleep
    for (size_t i = 0; i < sizeof(off_pins) / sizeof(off_pins[0]); i++)
    {
        gpio_hold_dis(off_pins[i]);
        gpio_set_direction(off_pins[i], GPIO_MODE_OUTPUT);
        gpio_set_level(off_pins[i], 0);
        gpio_hold_en(off_pins[i]);
    }
    gpio_deep_sleep_hold_en();

    // Wait for the power button to be released, otherwise we would wake immediately
    gpio_config_t btn_conf = {
        .pin_bit_mask = (1ULL << BTN_MID_PIN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE};
    gpio_config(&btn_conf);
    for (int i = 0; i < 100 && gpio_get_level(BTN_MID_PIN); i++) // up to ~10 s
    {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    vTaskDelay(pdMS_TO_TICKS(100)); // release debounce

    // Button is active high (divider from +VBAT through PON_BTN)
    ESP_ERROR_CHECK(esp_deep_sleep_enable_gpio_wakeup(1ULL << BTN_MID_PIN, ESP_GPIO_WAKEUP_GPIO_HIGH));
    esp_deep_sleep_start();
}

void PM_BootCheck(void)
{
    // Release pad holds left over from a previous soft-off
    gpio_deep_sleep_hold_dis();
    static const gpio_num_t off_pins[] = {PON_PIN, BB_5V_EN_PIN, DISP_PSU_EN_PIN, STATUS_LED_PIN};
    for (size_t i = 0; i < sizeof(off_pins) / sizeof(off_pins[0]); i++)
    {
        gpio_hold_dis(off_pins[i]);
    }

    // A power-on reset with USB present means USB was just plugged in (the
    // power button cannot cause a power-on reset while USB already holds VDD).
    // Button presses while soft-off arrive as a deep-sleep wake instead.
    if (esp_reset_reason() == ESP_RST_POWERON && usb_vbus_present())
    {
        PM_EnterSoftOff();
    }
}

void PM_Init(const PM_Config_t *config, SH1107_Handle_t *disp)
{
    p_pm_disp_dev = disp;

    if (config != NULL)
    {
        s_pon_pin = config->pon_pin;
        s_adc_handle = config->adc_handle;
        s_adc_channel = config->adc_channel;
        timeout_threshold_ms = config->inactivity_timeout_ms;

        // Setup System Power Control Pin as an Output
        if (s_pon_pin != GPIO_NUM_NC)
        {
            gpio_config_t io_conf = {
                .pin_bit_mask = (1ULL << s_pon_pin),
                .mode = GPIO_MODE_OUTPUT,
                .pull_up_en = GPIO_PULLUP_DISABLE,
                .pull_down_en = GPIO_PULLDOWN_DISABLE,
                .intr_type = GPIO_INTR_DISABLE};
            gpio_config(&io_conf);
        }

        PM_SetState(config->initial_state);
    }
    else
    {
        timeout_threshold_ms = 5000;
        PM_SetState(PM_STATE_ACTIVE);
    }

    PM_FeedActivity();
}

void PM_SetState(PM_State_t new_state)
{
    // Block low power entries if we are already safely proceeding through a requested shutdown loop
    if (current_power_state == PM_STATE_OFF && new_state == PM_STATE_LOW_POWER)
    {
        return;
    }

    current_power_state = new_state;

    switch (current_power_state)
    {
    case PM_STATE_ACTIVE:
        // Turn on the peripheral main power rail via ESP GPIO
        if (s_pon_pin != GPIO_NUM_NC)
        {
            gpio_set_level(s_pon_pin, 1);
        }
        // Enable high voltage display rail
        if (p_pm_disp_dev != NULL)
        {
            SH1107_SoftwareWakeup(p_pm_disp_dev);
            SH_set_VDISP_power(p_pm_disp_dev, 1);
            SH1107_Update(p_pm_disp_dev);
        }
        break;

    case PM_STATE_LOW_POWER:
        // Keep the main logic rail alive, but drop display power to save current
        if (p_pm_disp_dev != NULL)
        {
            SH_set_VDISP_power(p_pm_disp_dev, 0);
            SH1107_SoftwareWakeup(p_pm_disp_dev);
        }
        break;

    case PM_STATE_GO_TO_OFF:
        // Seed the countdown timer tracking point non-blockingly
        shutdown_start_tick = get_tick_ms();

        // Advance state machine natively to running shutdown state
        PM_SetState(PM_STATE_OFF);
        break;

    case PM_STATE_OFF:
        // Handled non-blockingly inside the system's periodic supervisor routine

        break;
    }
}

PM_State_t PM_GetState(void)
{
    return current_power_state;
}

void PM_FeedActivity(void)
{
    last_activity_tick = get_tick_ms();

    if (current_power_state == PM_STATE_LOW_POWER)
    {
        PM_SetState(PM_STATE_ACTIVE);
    }
}

void PM_Periodic_Handler(void)
{
    uint32_t now = get_tick_ms();

    // 1. Monitor inactivity timeouts if the device is currently fully active
    if (current_power_state == PM_STATE_ACTIVE && timeout_threshold_ms > 0)
    {
        if (((now - last_activity_tick) >= timeout_threshold_ms) && !current_power_status.USB_connected && current_UI_settings.display_sleep)
        {
            PM_SetState(PM_STATE_LOW_POWER);
        }
    }

    // 2. Non-blocking evaluation of the hardware cutoff execution timeline
    if (current_power_state == PM_STATE_OFF)
    {
        if ((now - shutdown_start_tick) >= shutdown_duration_ms)
        {
            // Countdown expired completely! Kill main power delivery rail
            if (s_pon_pin != GPIO_NUM_NC)
            {
                ESP_LOGW(TAG, "Shutdown complete. Disabling Power Rail!");
                gpio_set_level(s_pon_pin, 0);
            }

            // If USB is plugged in, +VDD stays powered regardless of PON,
            // so go to soft-off (deep sleep) instead of running on.
            if (gpio_get_level(USB_V_PRESENT_PIN))
            {
                if (p_pm_disp_dev != NULL)
                {
                    SH_set_VDISP_power(p_pm_disp_dev, 0);
                }
                PM_EnterSoftOff();
            }
        }
    }
}

uint32_t PM_GetShutdownTimeLeftMs(void)
{
    if (current_power_state != PM_STATE_OFF)
    {
        return 0;
    }

    uint32_t elapsed = get_tick_ms() - shutdown_start_tick;

    if (elapsed >= shutdown_duration_ms)
    {
        return 0;
    }

    return (shutdown_duration_ms - elapsed);
}

float PM_GetBatteryVoltage(void)
{
    int raw_adc_value = 0;
    if (s_adc_handle == NULL)
    {
        return 0.0f;
    }

    // 1. Fire a quick single-shot polling read from the ESP internal ADC unit
    esp_err_t ret = adc_oneshot_read(s_adc_handle, s_adc_channel, &raw_adc_value);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "ADC conversion sampling error failed");
        return 0.0f;
    }

    float measured_pin_voltage = 0.0f;

    // 2. Convert raw value to real millivolts using the factory eFuse curve
    if (s_cali_enabled)
    {
        int voltage_mv = 0;
        adc_cali_raw_to_voltage(s_adc_cali_handle, raw_adc_value, &voltage_mv);
        measured_pin_voltage = (float)voltage_mv / 1000.0f; // Convert mV to Volts
    }
    else
    {
        // Fallback uncalibrated math using the corrected ~3.9V full-scale factor
        measured_pin_voltage = ((float)raw_adc_value * 3.90f) / 4095.0f;
    }

    // 3. Scale back up through the physical voltage resistor divider
    return measured_pin_voltage * BATTERY_DIVIDER_RATIO;
}

uint8_t PM_GetBatteryPercentage(void)
{
    float current_voltage = PM_GetBatteryVoltage();

    if (current_voltage >= battery_table[0].voltage)
    {
        return 100;
    }
    if (current_voltage <= battery_table[NUM_CURVE_POINTS - 1].voltage)
    {
        return 0;
    }

    for (int i = 0; i < NUM_CURVE_POINTS - 1; i++)
    {
        if (current_voltage >= battery_table[i + 1].voltage)
        {
            Battery_Curve_Point_t high = battery_table[i];
            Battery_Curve_Point_t low = battery_table[i + 1];

            float voltage_range = high.voltage - low.voltage;
            float percentage_range = (float)(high.percentage - low.percentage);

            float factor = (current_voltage - low.voltage) / voltage_range;
            uint8_t calculated_percentage = low.percentage + (uint8_t)(factor * percentage_range);

            return calculated_percentage;
        }
    }

    return 0;
}

void PM_task(void *pvParameters)
{
    // 1. Initialize the ADC Unit Handle (Using ADC_UNIT_1)
    adc_oneshot_unit_handle_t adc1_handle = NULL;
    adc_oneshot_unit_init_cfg_t init_config = {
        .unit_id = ADC_UNIT_1,
        .clk_src = 0,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&init_config, &adc1_handle));

    // 2. Configure the Battery Monitor Channel
    // Note: Map your target SoC's specific channel matching BAT_ADC_PIN (GPIO 0).
    // On chips like the ESP32-C3/C6, GPIO 0 corresponds directly to ADC_CHANNEL_0.
    adc_channel_t bat_channel = ADC_CHANNEL_0;

    adc_oneshot_chan_cfg_t config_channel = {
        .bitwidth = ADC_BITWIDTH_DEFAULT, // Configures maximum 12-bit native resolution
        .atten = ADC_ATTEN_DB_12,         // Configures full scale range up to ~3.3V
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc1_handle, bat_channel, &config_channel));

    // 3. Assemble the Power Management Configuration Struct
    PM_Config_t pm_config = {
        .pon_pin = PON_PIN,              // GPIO 5
        .adc_handle = adc1_handle,       // Allocated unit handle
        .adc_channel = bat_channel,      // Selected channel
        .inactivity_timeout_ms = 30000,  // Enter sleep after 30 seconds of inactivity
        .initial_state = PM_STATE_ACTIVE // Boot directly into normal run mode
    };

    adc_cali_curve_fitting_config_t cali_config = {
        .unit_id = ADC_UNIT_1,
        .chan = bat_channel,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };

    if (adc_cali_create_scheme_curve_fitting(&cali_config, &s_adc_cali_handle) == ESP_OK)
    {
        s_cali_enabled = true;
        ESP_LOGI(TAG, "ADC Calibration curve successfully generated from eFuses.");
    }
    else
    {
        ESP_LOGW(TAG, "Failed to initialize ADC calibration! Using mathematical fallback.");
    }

    // 4. Fire the Module Initialization Engine
    PM_Init(&pm_config, &display_dev);
    uint8_t pm_task_counter = 0;
    while (1)
    {
        if (pm_task_counter % 8 == 0) // executed every 8th cycle
        {
            current_power_status.battery_voltage = PM_GetBatteryVoltage();
            current_power_status.percentage = PM_GetBatteryPercentage();
        }
        pm_task_counter++;
        current_power_status.USB_connected = gpio_get_level(USB_V_PRESENT_PIN);

        PM_Periodic_Handler();
        vTaskDelay(pdMS_TO_TICKS(250));
    }
}