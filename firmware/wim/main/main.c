#include "header.h"

SemaphoreHandle_t data_mutex = NULL;

SemaphoreHandle_t click_enable_semaphore = NULL;

void alive_indicator_task(void *pvParameters);

void app_main(void)
{
    // Stay off when merely plugged into USB (VDD is fed by USB, bypassing the PON latch)
    PM_BootCheck();

    click_enable_semaphore = xSemaphoreCreateBinary();
    io_init_power_management();

    NVS_Config_Init();
    NVS_Config_Load(&current_UI_settings);

    io_init_general_gpio();

    DetectorInit();

    xTaskCreate(
        detector_refresh_task,      // Function that implements the task
        "Detector refresh handler", // Text name for debugging
        4096,                       // Stack size in BYTES (different from vanilla FreeRTOS)
        NULL,                       // Parameter passed into the task
        5,                          // Priority (higher number = higher priority)
        NULL                        // Task handle (use if you want to delete/suspend it later)
    );

    xTaskCreate(
        alive_indicator_task, // Function that implements the task
        "Alive indicator",    // Text name for debugging
        4096,                 // Stack size in BYTES (different from vanilla FreeRTOS)
        NULL,                 // Parameter passed into the task
        5,                    // Priority (higher number = higher priority)
        NULL                  // Task handle (use if you want to delete/suspend it later)
    );

    xTaskCreate(
        vUserInterfaceTask,  // Function pointer to the task code
        "UserInterfaceTask", // Textual name tracked by the OS debugger
        4096,                // Stack Depth allocation (4KB safe boundary for snprintf layouts)
        NULL,                // Task input parameters parameter
        3,                   // Execution priority level (Adjust relative to processing loads)
        NULL                 // Task tracking handle
    );

    xTaskCreate(
        PM_task,                 // Function pointer to the task code
        "Power management task", // Textual name tracked by the OS debugger
        4096,                    // Stack Depth allocation (4KB safe boundary for snprintf layouts)
        NULL,                    // Task input parameters parameter
        3,                       // Execution priority level (Adjust relative to processing loads)
        NULL                     // Task tracking handle
    );

    xTaskCreate(
        ble_click_push_task,
        "ble_click",
        2048,
        NULL,
        5,
        &ble_click_task_handle
    );

    // Create the global Mutex
    data_mutex = xSemaphoreCreateMutex();

    // Start the BLE Engine
    ble_init_and_start();
}

void alive_indicator_task(void *pvParameters)
{
    // The task will toggle the LED every 500ms (1Hz blinking frequency)
    const TickType_t xDelay = pdMS_TO_TICKS(500);

    // Track the internal state of the LED
    uint32_t led_state = 0;

    ESP_LOGI("ALIVE_TASK", "Alive indicator task started.");

    while (1)
    {
        // Toggle the state flag
        led_state = !led_state;

        // Set the physical GPIO pin level
        gpio_set_level(STATUS_LED_PIN, led_state);

        // Block the task to allow lower priority tasks to execute
        vTaskDelay(xDelay);
    }
}