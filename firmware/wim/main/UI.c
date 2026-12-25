#include "header.h"

static const char *TAG = "UI_SYSTEM";

static UIMode_t current_mode = UI_MODE_DASHBOARD;

// 2. Hardware and Timing Trackers (Using esp_timer microsecond APIs)
static SH1107_Handle_t *p_ui_dev = NULL;
static uint32_t last_ui_tick = 0;
static uint32_t last_interaction_tick = 0;

#define UI_REFRESH_INTERVAL_MS 100
#define UI_INACTIVITY_TIMEOUT_MS 10000 // 10 seconds of no input = return to dashboard

// 3. Variables being toggled by the menu system
user_UI_settings_t current_UI_settings = {0, 1, 1, 1, 0};

// 4. Callback functions called upon confirmation
void config_save(void)
{
    NVS_Config_Save(&current_UI_settings);
    ledc_stop(buzzer.speed_mode, buzzer.ledc_channel, !current_UI_settings.click_enable);
}
void show_info(void) { current_mode = UI_MODE_INFO; }           // Replaces STM32 HAL_NVIC_SystemReset()
void system_shutdown(void) { PM_SetState(PM_STATE_GO_TO_OFF); } // Replaces STM32 HAL_NVIC_SystemReset()
void system_reset(void) { esp_restart(); }                      // Replaces STM32 HAL_NVIC_SystemReset()

// 5. Temporary storage used during ITEM_TOGGLE editing
static MenuItem *active_edit_item = NULL;
static bool temp_toggle_state = false;

char text_buffer[64];

// Forward declarations of Menu Containers
Menu MainMenu;
Menu SettingsMenu;

MenuItem main_items[] = {
    {.text = "Settings ->",
     .type = ITEM_SUBMENU,
     .target_submenu = &SettingsMenu},

    {.text = "Info",
     .type = ITEM_COMMAND,
     .action = &show_info},

    {.text = "Shutdown",
     .type = ITEM_COMMAND,
     .action = &system_shutdown},

    {.text = "Hard Reset",
     .type = ITEM_COMMAND,
     .action = &system_reset}};

MenuItem settings_items[] = {
    {.text = "Beep enable",
     .type = ITEM_TOGGLE,
     .toggle_variable = &current_UI_settings.beep_enabled,
     .callback_on = &config_save,
     .callback_off = &config_save},

    {.text = "Click enable",
     .type = ITEM_TOGGLE,
     .toggle_variable = &current_UI_settings.click_enable,
     .callback_on = &config_save,
     .callback_off = &config_save},

    {.text = "Hist. log  ",
     .type = ITEM_TOGGLE,
     .toggle_variable = &current_UI_settings.histogram_log,
     .callback_on = &config_save,
     .callback_off = &config_save},

    {.text = "Disp sleep",
     .type = ITEM_TOGGLE,
     .toggle_variable = &current_UI_settings.display_sleep,
     .callback_on = &config_save,
     .callback_off = &config_save}};

// Local private drawing declarations
static void Render_Dashboard(void);
static void Render_Histogram(void);
static void Render_CPS_graph(void);
static void Render_Menu(void);
static void Render_ToggleEdit(void);
static void Reset_Timeout(void);
static void Render_ShutdownScreen(void);
static void Render_InfoScreen(void);

// Helper function to fetch current uptime milliseconds safely on ESP
static uint32_t get_tick_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

UIMode_t UI_getMode()
{
    return current_mode;
}

void UI_Init(SH1107_Handle_t *dev)
{
    p_ui_dev = dev;
    if (p_ui_dev == NULL)
        return;

    // Initialize Menu Struct containers programmatically
    MainMenu.title = "MAIN MENU";
    MainMenu.items = main_items;
    MainMenu.item_count = sizeof(main_items) / sizeof(MenuItem);
    MainMenu.parent = NULL;
    MainMenu.cursor_position = 0;

    SettingsMenu.title = "SETTINGS";
    SettingsMenu.items = settings_items;
    SettingsMenu.item_count = sizeof(settings_items) / sizeof(MenuItem);
    SettingsMenu.parent = &MainMenu;
    SettingsMenu.cursor_position = 0;

    SH1107_Clear(p_ui_dev);
    GF_DrawText(p_ui_dev, 0, 5, "ScintiCore", OLED_COLOR_WHITE, OLED_COLOR_BLACK, 2);
    snprintf(text_buffer, sizeof(text_buffer), "Designed by ok1gal");
    GF_DrawText(p_ui_dev, 0, 64 - 19, text_buffer, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);
    snprintf(text_buffer, sizeof(text_buffer), "Build %s", __DATE__);
    GF_DrawText(p_ui_dev, 0, 64 - 9, text_buffer, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);
    SH1107_Update(p_ui_dev);

    vTaskDelay(pdMS_TO_TICKS(2000));

    Menu_Init(&MainMenu);

    last_ui_tick = get_tick_ms();
    Reset_Timeout();
}

// Resets inactivity timer whenever a user touches any hardware button
static void Reset_Timeout(void)
{
    last_interaction_tick = get_tick_ms();
}

void UI_Periodic_Handler(void)
{
    if (p_ui_dev == NULL)
        return;

    uint32_t current_tick = get_tick_ms();

    PM_State_t current_power = PM_GetState();

    if (current_power == PM_STATE_OFF)
    {
        current_mode = UI_MODE_SHUTDOWN;
    }
    else if (current_mode == UI_MODE_SHUTDOWN && current_power == PM_STATE_ACTIVE)
    {
        current_mode = UI_MODE_DASHBOARD;
    }
    else if (current_mode != UI_MODE_DASHBOARD &&
             current_mode != UI_MODE_HISTOGRAM &&
             current_mode != UI_MODE_CPS_GRAPH &&
             current_mode != UI_MODE_SHUTDOWN)
    {
        if ((current_tick - last_interaction_tick) >= UI_INACTIVITY_TIMEOUT_MS)
        {
            current_mode = UI_MODE_DASHBOARD;
        }
    }

    // Rate-limited non-blocking screen rendering task
    if ((current_tick - last_ui_tick) >= UI_REFRESH_INTERVAL_MS)
    {
        last_ui_tick = current_tick;
        SH1107_Clear(p_ui_dev);

        switch (current_mode)
        {
        case UI_MODE_DASHBOARD:
            Render_Dashboard();
            break;
        case UI_MODE_HISTOGRAM:
            Render_Histogram();
            break;
        case UI_MODE_CPS_GRAPH:
            Render_CPS_graph();
            break;
        case UI_MODE_MENU:
            Render_Menu();
            break;
        case UI_MODE_TOGGLE_EDIT:
            Render_ToggleEdit();
            break;
        case UI_MODE_INFO:
            Render_InfoScreen();
            break;
        case UI_MODE_SHUTDOWN:
            Render_ShutdownScreen();
            break;
        }

        SH1107_Update(p_ui_dev);
    }
}

/* ========================================================================
   BUTTON HANDLING INTERFACES
   ======================================================================== */

void UI_Button_Down(void)
{
    Reset_Timeout();

    switch (current_mode)
    {
    case UI_MODE_DASHBOARD:
        current_mode = UI_MODE_MENU;
        break;

    case UI_MODE_HISTOGRAM:
        current_mode = UI_MODE_MENU;
        break;

    case UI_MODE_CPS_GRAPH:
        current_mode = UI_MODE_MENU;
        break;

    case UI_MODE_MENU:
        Menu_ProcessDown();
        break;

    case UI_MODE_TOGGLE_EDIT:
        temp_toggle_state = !temp_toggle_state;
        break;

    case UI_MODE_INFO:
        break;

    case UI_MODE_SHUTDOWN:
        break;
    }
}

void UI_Button_Enter(void)
{
    Reset_Timeout();

    switch (current_mode)
    {
    case UI_MODE_DASHBOARD:
        current_mode = UI_MODE_HISTOGRAM;
        break;

    case UI_MODE_HISTOGRAM:
        current_mode = UI_MODE_CPS_GRAPH;
        break;

    case UI_MODE_CPS_GRAPH:
        current_mode = UI_MODE_DASHBOARD;
        break;

    case UI_MODE_MENU:
    {
        Menu *current_menu = Menu_GetCurrentMenu();
        MenuItem *selected = &current_menu->items[current_menu->cursor_position];

        if (selected->type == ITEM_TOGGLE)
        {
            active_edit_item = selected;
            temp_toggle_state = *(selected->toggle_variable);
            current_mode = UI_MODE_TOGGLE_EDIT;
        }
        else
        {
            Menu_ProcessEnter();
        }
    }
    break;

    case UI_MODE_TOGGLE_EDIT:
        if (active_edit_item != NULL && active_edit_item->toggle_variable != NULL)
        {
            *(active_edit_item->toggle_variable) = temp_toggle_state;

            if (temp_toggle_state && active_edit_item->callback_on != NULL)
            {
                active_edit_item->callback_on();
            }
            else if (!temp_toggle_state && active_edit_item->callback_off != NULL)
            {
                active_edit_item->callback_off();
            }
        }
        current_mode = UI_MODE_MENU;
        break;

    case UI_MODE_INFO:
        break;

    case UI_MODE_SHUTDOWN:
        break;
    }
}

void UI_Button_Back(void)
{
    Reset_Timeout();

    switch (current_mode)
    {
    case UI_MODE_DASHBOARD:
        break;

    case UI_MODE_HISTOGRAM:
        break;

    case UI_MODE_CPS_GRAPH:
        for (int i = 0; i < 200; i++)
        {
            last200cps[i] = last200cps[199];
        }
        break;

    case UI_MODE_MENU:
    {
        Menu *current_menu = Menu_GetCurrentMenu();
        if (current_menu->parent == NULL)
        {
            current_mode = UI_MODE_DASHBOARD;
        }
        else
        {
            Menu_ProcessBack();
        }
    }
    break;

    case UI_MODE_TOGGLE_EDIT:
        current_mode = UI_MODE_MENU;
        break;

    case UI_MODE_INFO:
        current_mode = UI_MODE_MENU;
        break;

    case UI_MODE_SHUTDOWN:
        break;
    }
}

/* ========================================================================
   LOCAL UI DRAWING ENGINE ROUTINES
   ======================================================================== */

static void Render_Dashboard(void)
{
    // GF_DrawRect(p_ui_dev, 0, 0, p_ui_dev->width, p_ui_dev->height, OLED_COLOR_WHITE);

    snprintf(text_buffer, sizeof(text_buffer), "%.1f%cC", detector_temperature, 128);
    GF_DrawText(p_ui_dev, 0, 0, text_buffer, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);

    if (ble_device_connected)
    {
        GF_DrawBitmap8x8(p_ui_dev, 40, 0, ble_icon_bitmap, OLED_COLOR_WHITE, OLED_COLOR_BLACK);
    }

    snprintf(text_buffer, sizeof(text_buffer), "%d%%", current_power_status.percentage);
    GF_DrawText(p_ui_dev, 100, 0, text_buffer, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);

    GF_DrawHLine(p_ui_dev, 0, 8, p_ui_dev->width, OLED_COLOR_WHITE);

    snprintf(text_buffer, sizeof(text_buffer), "%.2fuSv/h", equivalent_dose_usvh);
    GF_DrawText(p_ui_dev, 0, 12, text_buffer, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 2);

    snprintf(text_buffer, sizeof(text_buffer), "%ucps", CPS);
    GF_DrawText(p_ui_dev, 0, 12 + 17, text_buffer, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 2);

    snprintf(text_buffer, sizeof(text_buffer), "%.3fuSv", live_total_dose);
    GF_DrawText(p_ui_dev, 0, 50, text_buffer, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);
}

static void Render_Histogram(void)
{
    // GF_DrawRect(p_ui_dev, 0, 0, p_ui_dev->width, p_ui_dev->height, OLED_COLOR_WHITE);

    snprintf(text_buffer, sizeof(text_buffer), "%.1f%cC", detector_temperature, 128);
    GF_DrawText(p_ui_dev, 0, 0, text_buffer, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);

    if (ble_device_connected)
    {
        GF_DrawBitmap8x8(p_ui_dev, 40, 0, ble_icon_bitmap, OLED_COLOR_WHITE, OLED_COLOR_BLACK);
    }

    snprintf(text_buffer, sizeof(text_buffer), "%d%%", current_power_status.percentage);
    GF_DrawText(p_ui_dev, 100, 0, text_buffer, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);

    GF_DrawHLine(p_ui_dev, 0, 8, p_ui_dev->width, OLED_COLOR_WHITE);

    uint8_t graph_heights[128];

    // 1. Clear the screen or graph area first if needed
    // (Depending on your library, e.g., GF_ClearScreen or drawing a black box)

    // 2. Compute the scaled heights (0 to 56) using the previous function
    GF_ScaleHistogram(histogram, graph_heights, current_UI_settings.histogram_log);

    // 3. Render the graph columns using your GF_DrawVLine
    for (int x = 0; x < 128; x++)
    {
        uint8_t h = graph_heights[x];

        if (h > 0)
        {
            // Calculate the top-most pixel of the bar
            // If h = 56, start_y = 64 - 56 = 8. It draws down from 8 to 63.
            // If h = 1,  start_y = 64 - 1  = 63. It draws exactly 1 pixel at 63.
            int16_t start_y = 64 - h;

            // Draw the vertical column line
            GF_DrawVLine(p_ui_dev, x, start_y, h, true);
        }
        else
        {
            // Optional: Draw a single baseline dot at the very bottom row (Y=63)
            // so an empty bin channel still shows a clear ground floor.
            GF_DrawPixel(p_ui_dev, x, 63, true);
        }
    }
}

static void Render_CPS_graph(void)
{
    snprintf(text_buffer, sizeof(text_buffer), "%.1f%cC", detector_temperature, 128);
    GF_DrawText(p_ui_dev, 0, 0, text_buffer, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);

    if (ble_device_connected)
    {
        GF_DrawBitmap8x8(p_ui_dev, 40, 0, ble_icon_bitmap, OLED_COLOR_WHITE, OLED_COLOR_BLACK);
    }

    snprintf(text_buffer, sizeof(text_buffer), "%d%%", current_power_status.percentage);
    GF_DrawText(p_ui_dev, 100, 0, text_buffer, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);

    GF_DrawCPSChart(p_ui_dev, 0, 9, 128, 64 - 8, last200cps, 200);

    snprintf(text_buffer, sizeof(text_buffer), "%ucps", CPS);
    GF_DrawTextInvert(p_ui_dev, 128-((strlen(text_buffer))*6), 64-9, text_buffer, 1);
}

static void Render_Menu(void)
{
    Menu *menu = Menu_GetCurrentMenu();
    uint8_t active_row = Menu_GetCursorPosition();

// The maximum number of items that can physically fit on this screen at once
#define MAX_VISIBLE_ITEMS 4

    static Menu *last_menu = NULL;
    static uint8_t start_item = 0;

    // Context Check: If the user switched menus, reset the viewport frame back to top
    if (menu != last_menu)
    {
        last_menu = menu;
        start_item = 0;
    }

    // Viewport Math: Slide the window down if the cursor goes past the bottom visible item
    if (active_row >= start_item + MAX_VISIBLE_ITEMS)
    {
        start_item = active_row - MAX_VISIBLE_ITEMS + 1;
    }
    // Viewport Math: Slide the window up if the cursor goes above the top visible item
    else if (active_row < start_item)
    {
        start_item = active_row;
    }

    // Render the Static Menu Title Header
    GF_DrawText(p_ui_dev, 5, 2, menu->title, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);
    GF_DrawHLine(p_ui_dev, 0, 13, p_ui_dev->width, OLED_COLOR_WHITE);

    char row_buffer[32];
    uint8_t y_spacing = 10;

    // Loop through only the sub-slice of items that fit inside the visible viewport window
    for (uint8_t i = start_item; i < menu->item_count && i < start_item + MAX_VISIBLE_ITEMS; i++)
    {
        Menu_GetItemText(&menu->items[i], row_buffer, sizeof(row_buffer));

        // CRITICAL: Calculate Y relative to the starting item of our window context
        uint8_t current_y = 16 + ((i - start_item) * y_spacing);

        if (i == active_row)
        {
            char selected_string[36];
            snprintf(selected_string, sizeof(selected_string), "> %s", row_buffer);
            GF_DrawText(p_ui_dev, 2, current_y, selected_string, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);
        }
        else
        {
            char normal_string[36];
            snprintf(normal_string, sizeof(normal_string), "  %s", row_buffer);
            GF_DrawText(p_ui_dev, 2, current_y, normal_string, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);
        }
    }
}

static void Render_ToggleEdit(void)
{
    if (active_edit_item == NULL)
        return;

    GF_DrawText(p_ui_dev, 5, 2, "ADJUST SETTING", OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);
    GF_DrawHLine(p_ui_dev, 0, 13, p_ui_dev->width, OLED_COLOR_WHITE);

    GF_DrawText(p_ui_dev, 5, 18, active_edit_item->text, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);

    if (temp_toggle_state == true)
    {
        GF_DrawText(p_ui_dev, 15, 34, "  OFF", OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);
        GF_DrawText(p_ui_dev, 15, 46, "> ON", OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);
    }
    else
    {
        GF_DrawText(p_ui_dev, 15, 34, "> OFF", OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);
        GF_DrawText(p_ui_dev, 15, 46, "  ON", OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);
    }
}

static void Render_InfoScreen(void)
{
    SH1107_Clear(p_ui_dev);

    snprintf(text_buffer, sizeof(text_buffer), "%.1f%cC", detector_temperature, 128);
    GF_DrawText(p_ui_dev, 0, 0, text_buffer, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);

    if (ble_device_connected)
    {
        GF_DrawBitmap8x8(p_ui_dev, 40, 0, ble_icon_bitmap, OLED_COLOR_WHITE, OLED_COLOR_BLACK);
    }

    snprintf(text_buffer, sizeof(text_buffer), "%d%%", current_power_status.percentage);
    GF_DrawText(p_ui_dev, 100, 0, text_buffer, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);

    GF_DrawHLine(p_ui_dev, 0, 8, p_ui_dev->width, OLED_COLOR_WHITE);

    GF_DrawText(p_ui_dev, 0, 11, "ScintiCore", OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);

    uint8_t mac_bytes[6];
    esp_err_t ret = esp_read_mac(mac_bytes, ESP_MAC_BT);

    if (ret == ESP_OK)
    {
        snprintf(text_buffer, sizeof(text_buffer), "MAC:%02X:%02X:%02X:%02X:%02X:%02X",
                 mac_bytes[0], mac_bytes[1], mac_bytes[2],
                 mac_bytes[3], mac_bytes[4], mac_bytes[5]);

        GF_DrawText(p_ui_dev, 0, 21, text_buffer, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);
    }
    else
    {
        GF_DrawText(p_ui_dev, 100, 21, "MAC error", OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);
    }

    snprintf(text_buffer, sizeof(text_buffer), "Build %s", __DATE__);
    GF_DrawText(p_ui_dev, 0, 31, text_buffer, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);

    snprintf(text_buffer, sizeof(text_buffer), "Type: %s", detector_type_enum[current_det_conf.type]);
    GF_DrawText(p_ui_dev, 0, 41, text_buffer, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);
}

static void Render_ShutdownScreen(void)
{
    SH1107_Clear(p_ui_dev);

    GF_DrawText(p_ui_dev, 20, 10, "TURNING OFF", OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);
    GF_DrawHLine(p_ui_dev, 0, 23, p_ui_dev->width, OLED_COLOR_WHITE);

    uint32_t time_left_ms = PM_GetShutdownTimeLeftMs();
    uint32_t seconds_left = (time_left_ms + 999) / 1000;

    char countdown_str[16];
    snprintf(countdown_str, sizeof(countdown_str), "In %lus...", seconds_left);

    GF_DrawText(p_ui_dev, 35, 36, countdown_str, OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);
}