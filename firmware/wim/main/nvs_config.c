#include "header.h"

static const char *TAG = "NVS_CONFIG";
#define NVS_NAMESPACE "ui_settings"

esp_err_t NVS_Config_Init(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_LOGW(TAG, "NVS partition truncated or updated. Erasing and retrying...");
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }

    if (ret == ESP_OK)
    {
        ESP_LOGI(TAG, "NVS Flash Driver initialized successfully.");
    }
    else
    {
        ESP_LOGE(TAG, "Fatal error initializing NVS Flash: %s", esp_err_to_name(ret));
    }
    return ret;
}

void NVS_Config_Load(user_UI_settings_t *settings)
{
    if (settings == NULL)
        return;

    nvs_handle_t nvs_handle;

    // 1. Establish hardcoded factory fallbacks first
    settings->beep_enabled = true;
    settings->click_enable = true;
    settings->histogram_log = false;
    settings->display_sleep = true;

    // 2. Attempt to pull live modifications from flash
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs_handle) == ESP_OK)
    {
        uint8_t val = 0;

        if (nvs_get_u8(nvs_handle, "beep_en", &val) == ESP_OK)
        {
            settings->beep_enabled = (bool)val;
        }
        if (nvs_get_u8(nvs_handle, "click_en", &val) == ESP_OK)
        {
            settings->click_enable = (bool)val;
        }
        if (nvs_get_u8(nvs_handle, "hist_log", &val) == ESP_OK)
        {
            settings->histogram_log = (bool)val;
        }
        if (nvs_get_u8(nvs_handle, "disp_sleep", &val) == ESP_OK)
        {
            settings->display_sleep = (bool)val;
        }

        nvs_close(nvs_handle);
        ESP_LOGI(TAG, "Active user profile loaded cleanly from Flash storage.");
    }
    else
    {
        ESP_LOGW(TAG, "Namespace empty or uninitialized. Default configurations loaded.");
    }
}

void NVS_Config_Save(const user_UI_settings_t *settings)
{
    if (settings == NULL)
        return;

    nvs_handle_t nvs_handle;

    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs_handle) == ESP_OK)
    {
        nvs_set_u8(nvs_handle, "beep_en", (uint8_t)settings->beep_enabled);
        nvs_set_u8(nvs_handle, "click_en", (uint8_t)settings->click_enable);
        nvs_set_u8(nvs_handle, "hist_log", (uint8_t)settings->histogram_log);
        nvs_set_u8(nvs_handle, "disp_sleep", (uint8_t)settings->display_sleep);

        esp_err_t err = nvs_commit(nvs_handle);
        nvs_close(nvs_handle);

        if (err == ESP_OK)
        {
            ESP_LOGI(TAG, "Configurations successfully saved to Flash.");
        }
        else
        {
            ESP_LOGE(TAG, "NVS Write complete but Commit failed: %s", esp_err_to_name(err));
        }
    }
    else
    {
        ESP_LOGE(TAG, "Failed to open NVS namespace for saving.");
    }
}