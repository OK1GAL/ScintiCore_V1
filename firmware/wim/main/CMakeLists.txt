idf_component_register(
        SRCS 
        "main.c"
        "detector.c"
        "io_init.c"
        "buttons.c"
        "menu.c"
        "sh1107.c"
        "UI.c"
        "UI_task.c"
        "power_management.c"
        "graphics.c"
        "fonts.c"
        "speaker.c"
        "nvs_config.c"
        "ble_task.c"
        "ble_clicks.c"
        
        INCLUDE_DIRS "."
        
        PRIV_REQUIRES 
        esp_driver_gpio
        esp_driver_uart
        esp_driver_i2c
        esp_driver_ledc
        esp_adc
        esp_timer
        nvs_flash
        bt
        )
