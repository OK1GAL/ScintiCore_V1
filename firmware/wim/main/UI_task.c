#include "header.h"

static const char *TASK_TAG = "UI_TASK";

// Allocation handles
static Button_t BTN_MID;
SH1107_Handle_t display_dev;

// External handles required from your project configuration
extern i2c_master_bus_handle_t i2c_bus_handle;
Speaker_Handle_t buzzer = {
    .en1_pin      = GPIO_NUM_NC,         // Change to actual GPIO if using amp gain controls, otherwise NC
    .en2_pin      = GPIO_NUM_NC,         // Change to actual GPIO if using amp gain controls, otherwise NC
    .speed_mode   = LEDC_LOW_SPEED_MODE, // Standard low speed mode for ESP32/ESP32-S3/C3
    .ledc_channel = LEDC_CHANNEL_0,      // Hardware PWM channel 0
    .ledc_timer   = LEDC_TIMER_0         // Hardware timer 0
};

void vUserInterfaceTask(void *pvParameters)
{
    ESP_LOGI(TASK_TAG, "Starting UI Task Initialization...");
    io_init_i2c_bus();
    io_init_speaker_pwm();

    /* ========================================================================
       1. INITIALIZE THE OLED DISPLAY (No Hardware Reset Pin)
       ======================================================================== */
    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = SH1107_I2C_ADDR,
        .scl_speed_hz = 400000, // 400kHz Fast Mode
    };

    // Register display device handle to the existing master bus config
    ESP_ERROR_CHECK(i2c_master_bus_add_device(i2c_bus_handle, &dev_cfg, &display_dev.i2c_dev));

    // Map your screen geometry and power hardware layout configurations
    display_dev.en_pin = DISP_PSU_EN_PIN;     // Set your actual VDISP Power pin
    display_dev.width = 128;
    display_dev.height = 64;
    display_dev.offset = 0x60;
    display_dev.rotation = SH1107_ROT_90;

    // Allocate the screen RAM array tracking footprint
    static uint8_t screen_ram_buffer[128 * (128 / 8)];
    display_dev.buffer = screen_ram_buffer;
    display_dev.bufferSize = sizeof(screen_ram_buffer);

    SH1107_Init(&display_dev);

    // Run underlying state-machine register sequences
    UI_Init(&display_dev);

    /* ========================================================================
       2. INITIALIZE ONE POLLED INPUT BUTTON
       ======================================================================== */
    BTN_MID.pin = BTN_MID_PIN;  // Example: Boot button pin mapping
    BTN_MID.inverted = false;    // Set true if button ties to GND when closed
    BTN_MID.debounceDelay = 40; // Time window filter in milliseconds
    Button_Init(&BTN_MID);
    Speaker_Init(&buzzer);

    ESP_LOGI(TASK_TAG, "Initialization complete. Entering tracking loop...");

    /* ========================================================================
       3. MAIN PERIODIC CORE EXECUTION LOOP
       ======================================================================== */
    const TickType_t xDelayPeriod = pdMS_TO_TICKS(20); // Poll button events at 50Hz
    PM_SetState(PM_STATE_ACTIVE);

    xSemaphoreGive(click_enable_semaphore);

    while (1)
    {
        Speaker_Update(&buzzer);
        ButtonEvent_t event = Button_Process(&BTN_MID);

        switch (event)
        {
        case BUTTON_EVENT_SINGLE_CLICK:
            if (PM_GetState() == PM_STATE_ACTIVE)
            {
                Speaker_StartSingleBeep(&buzzer, 1000, 50);
                UI_Button_Down();
            }
            else if (PM_GetState() == PM_STATE_OFF)
            {
            }
            else
            {
                Speaker_StartTwoToneBeep(&buzzer, 2000, 100, 0, 3000, 100);
            }
            PM_FeedActivity();
            break;

        case BUTTON_EVENT_DOUBLE_CLICK:
            if (PM_GetState() == PM_STATE_ACTIVE)
            {
                Speaker_StartDoubleBeep(&buzzer, 1000, 50, 80);
                UI_Button_Enter();
                if (UI_getMode() == UI_MODE_DASHBOARD)
                {
                    //placeholder
                }
            }
            else if (PM_GetState() == PM_STATE_OFF)
            {
                Speaker_Stop(&buzzer);
                Speaker_StartSingleBeep(&buzzer, 1000, 100);
                PM_SetState(PM_STATE_ACTIVE);
            }
            else
            {
                Speaker_StartTwoToneBeep(&buzzer, 2000, 100, 0, 3000, 100);
            }
            PM_FeedActivity();
            break;

        case BUTTON_EVENT_LONG_PRESS:
            if (PM_GetState() == PM_STATE_ACTIVE)
            {
                Speaker_StartSingleBeep(&buzzer, 1000, 200);
                UI_Button_Back();
            }
            else if (PM_GetState() == PM_STATE_OFF)
            {
                Speaker_Stop(&buzzer);
                Speaker_StartSingleBeep(&buzzer, 1000, 100);
            }
            else
            {
                Speaker_StartTwoToneBeep(&buzzer, 2000, 100, 0, 3000, 100);
            }
            PM_FeedActivity();
            break;

        case BUTTON_EVENT_SHUTDOWN_PRESS:

            //Speaker_StartAlarm(&buzzer, 4500, 200, 4000, 200);

            PM_SetState(PM_STATE_GO_TO_OFF);
            break;

        default:
            break;
        }

        // Keep the screen refresh state processing updated (runs at 100ms limits internally)
        UI_Periodic_Handler();

        // Feed the FreeRTOS watchdog and yield back to lower priority operations
        vTaskDelay(xDelayPeriod);
    }
}