#include "header.h"

static const char *TAG = "BLE_TASK";
bool ble_device_connected = false;
static uint16_t conn_handle = BLE_HS_CONN_HANDLE_NONE;

// --- Characteristic Handles (Used to send notifications) ---
uint16_t telemetry_handle;
uint16_t spec_data_handle;

// --- Spectrum Request State Machine ---
static bool pending_spectrum_req = false;
static uint16_t req_start_idx = 0;
static uint16_t req_len = 0;

// ==========================================================
// 1. UUID Definitions (NimBLE expects Little-Endian byte order)
// Base UUID: 555a0000-0000-467a-9538-01f0652c74e8
// ==========================================================
static const ble_uuid128_t svc_uuid =
    BLE_UUID128_INIT(0xe8, 0x74, 0x2c, 0x65, 0xf0, 0x01, 0x38, 0x95, 0x7a, 0x46, 0x00, 0x00, 0x01, 0x00, 0x5a, 0x55);

static const ble_uuid128_t char_telem_uuid = BLE_UUID128_INIT(0xe8, 0x74, 0x2c, 0x65, 0xf0, 0x01, 0x38, 0x95, 0x7a, 0x46, 0x00, 0x00, 0x02, 0x00, 0x5a, 0x55);
static const ble_uuid128_t char_hw_stats_uuid = BLE_UUID128_INIT(0xe8, 0x74, 0x2c, 0x65, 0xf0, 0x01, 0x38, 0x95, 0x7a, 0x46, 0x00, 0x00, 0x03, 0x00, 0x5a, 0x55);
static const ble_uuid128_t char_det_conf_uuid = BLE_UUID128_INIT(0xe8, 0x74, 0x2c, 0x65, 0xf0, 0x01, 0x38, 0x95, 0x7a, 0x46, 0x00, 0x00, 0x04, 0x00, 0x5a, 0x55);
static const ble_uuid128_t char_ui_conf_uuid = BLE_UUID128_INIT(0xe8, 0x74, 0x2c, 0x65, 0xf0, 0x01, 0x38, 0x95, 0x7a, 0x46, 0x00, 0x00, 0x05, 0x00, 0x5a, 0x55);
static const ble_uuid128_t char_cmd_uuid = BLE_UUID128_INIT(0xe8, 0x74, 0x2c, 0x65, 0xf0, 0x01, 0x38, 0x95, 0x7a, 0x46, 0x00, 0x00, 0x06, 0x00, 0x5a, 0x55);
static const ble_uuid128_t char_spec_req_uuid = BLE_UUID128_INIT(0xe8, 0x74, 0x2c, 0x65, 0xf0, 0x01, 0x38, 0x95, 0x7a, 0x46, 0x00, 0x00, 0x07, 0x00, 0x5a, 0x55);
static const ble_uuid128_t char_spec_data_uuid = BLE_UUID128_INIT(0xe8, 0x74, 0x2c, 0x65, 0xf0, 0x01, 0x38, 0x95, 0x7a, 0x46, 0x00, 0x00, 0x08, 0x00, 0x5a, 0x55);
static const ble_uuid128_t char_pm_cmd_uuid = BLE_UUID128_INIT(0xe8, 0x74, 0x2c, 0x65, 0xf0, 0x01, 0x38, 0x95, 0x7a, 0x46, 0x00, 0x00, 0x09, 0x00, 0x5a, 0x55);
static const ble_uuid128_t char_click_stream_uuid = BLE_UUID128_INIT(0xe8, 0x74, 0x2c, 0x65, 0xf0, 0x01, 0x38, 0x95, 0x7a, 0x46, 0x00, 0x00, 0x0a, 0x00, 0x5a, 0x55);

uint16_t click_stream_handle;
// ==========================================================
// 2. GATT Access Callbacks
// ==========================================================
static int gatt_svr_access_cb(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    const ble_uuid_t *uuid = ctxt->chr->uuid;

    // --- READ / WRITE: UI Configuration ---
    if (ble_uuid_cmp(uuid, &char_ui_conf_uuid.u) == 0)
    {
        if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR)
        {
            uint8_t data[5];
            int rc = os_mbuf_copydata(ctxt->om, 0, 5, data);
            if (rc == 0)
            {
                current_UI_settings.beep_enabled = data[0];
                current_UI_settings.click_enable = data[1];
                current_UI_settings.histogram_log = data[2];
                current_UI_settings.display_sleep = data[3];
                current_UI_settings.ble_clicks_enabled = data[4];

                NVS_Config_Save(&current_UI_settings);
                ledc_stop(buzzer.speed_mode, buzzer.ledc_channel, !current_UI_settings.click_enable);
            }
            return rc;
        }
        else if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR)
        {
            uint8_t data[5] = {
                current_UI_settings.beep_enabled,
                current_UI_settings.click_enable,
                current_UI_settings.histogram_log,
                current_UI_settings.display_sleep,
                current_UI_settings.ble_clicks_enabled};
            return os_mbuf_append(ctxt->om, data, sizeof(data));
        }
    }

    // --- READ / WRITE: Detector Config ---
    else if (ble_uuid_cmp(uuid, &char_det_conf_uuid.u) == 0)
    {
        if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR)
        {
            uint8_t data[12]; // Increased buffer to 12 bytes
            int rc = os_mbuf_copydata(ctxt->om, 0, 12, data);
            if (rc == 0)
            {
                bool trigger_mult_offset_update = false;
                bool trigger_divider_update = false;

                // 1. Extract the incoming multi-byte values into temporary variables
                float new_mult;
                int new_offset;
                uint16_t new_divider;

                memcpy(&new_mult, &data[2], 4);
                memcpy(&new_offset, &data[6], 4);
                memcpy(&new_divider, &data[10], 2); // Extract the new 2-byte divider

                // 2. Safely check against current structure
                if (xSemaphoreTake(data_mutex, pdMS_TO_TICKS(100)))
                {
                    // Update peripherals regardless
                    current_det_conf.buzzer = data[0];
                    current_det_conf.vibrator = data[1];

                    // Check if the multiplier or offset actually changed
                    if (current_det_conf.en_mult != new_mult || current_det_conf.en_offset != new_offset)
                    {
                        current_det_conf.en_mult = new_mult;
                        current_det_conf.en_offset = new_offset;
                        trigger_mult_offset_update = true;
                    }

                    // Check if the indicator divider actually changed
                    if (current_det_conf.indicator_divider != new_divider)
                    {
                        current_det_conf.indicator_divider = new_divider;
                        trigger_divider_update = true;
                    }

                    xSemaphoreGive(data_mutex);
                }

                // 3. Trigger the safe update request functions only if values changed
                if (trigger_mult_offset_update)
                {
                    DetectorRequestWriteEnMultOffset(new_mult, new_offset);
                }

                if (trigger_divider_update)
                {
                    DetectorRequestWriteIndicatorDivider(new_divider);
                }
            }
            return rc;
        }
        else if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR)
        {
            uint8_t data[12]; // Increased buffer to 12 bytes

            // Read from current_det_conf as requested
            if (xSemaphoreTake(data_mutex, pdMS_TO_TICKS(100)))
            {
                data[0] = current_det_conf.buzzer;
                data[1] = current_det_conf.vibrator;
                memcpy(&data[2], &current_det_conf.en_mult, 4);
                memcpy(&data[6], &current_det_conf.en_offset, 4);
                memcpy(&data[10], &current_det_conf.indicator_divider, 2); // Pack the 2-byte divider

                xSemaphoreGive(data_mutex);
                return os_mbuf_append(ctxt->om, data, sizeof(data));
            }
            return BLE_ATT_ERR_UNLIKELY;
        }
    }

    // --- READ: Hardware Stats ---
    else if (ble_uuid_cmp(uuid, &char_hw_stats_uuid.u) == 0)
    {
        uint8_t data[8];
        if (xSemaphoreTake(data_mutex, pdMS_TO_TICKS(100)))
        {
            memcpy(&data[0], &current_det_conf.temp, 4);
            memcpy(&data[4], &current_det_conf.bias, 4);
            xSemaphoreGive(data_mutex);
            return os_mbuf_append(ctxt->om, data, sizeof(data));
        }
        return BLE_ATT_ERR_UNLIKELY;
    }

    // --- WRITE: Commands (Clear Spectrum) ---
    else if (ble_uuid_cmp(uuid, &char_cmd_uuid.u) == 0)
    {
        uint8_t cmd;
        if (os_mbuf_copydata(ctxt->om, 0, 1, &cmd) == 0 && cmd == 0x01)
        {
            DetectorRequestClearHistogram();
            ESP_LOGI(TAG, "Command received: Spectrum Cleared");
        }
        return 0;
    }

    // --- WRITE: Spectrum Request ---
    else if (ble_uuid_cmp(uuid, &char_spec_req_uuid.u) == 0)
    {
        uint8_t data[4];
        if (os_mbuf_copydata(ctxt->om, 0, 4, data) == 0)
        {
            req_start_idx = data[0] | (data[1] << 8);
            req_len = data[2] | (data[3] << 8);
            pending_spectrum_req = true; // Flags the main loop to blast data
            ESP_LOGI(TAG, "Spectrum requested: Start=%d, Len=%d", req_start_idx, req_len);
        }
        return 0;
    }

    // --- WRITE: Power Command ---
    else if (ble_uuid_cmp(uuid, &char_pm_cmd_uuid.u) == 0)
    {
        if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR)
        {
            uint8_t cmd;
            int rc = os_mbuf_copydata(ctxt->om, 0, 1, &cmd);
            if (rc == 0)
            {
                // If the app sends 0x01, trigger the shutdown sequence
                if (cmd == 0x69)
                {
                    // ESP_LOGI(TAG, "Power OFF command received via BLE");
                    PM_SetState(PM_STATE_GO_TO_OFF);
                }
            }
            return rc;
        }
    }

    return BLE_ATT_ERR_UNLIKELY;
}

// ==========================================================
// 3. GATT Service Table Definition
// ==========================================================
static const struct ble_gatt_svc_def gatt_svr_svcs[] = {
    {.type = BLE_GATT_SVC_TYPE_PRIMARY,
     .uuid = &svc_uuid.u,
     .characteristics = (struct ble_gatt_chr_def[]){
         {
             .uuid = &char_telem_uuid.u,
             .access_cb = gatt_svr_access_cb, // <-- THE FIX: Added callback
             .flags = BLE_GATT_CHR_F_NOTIFY,
             .val_handle = &telemetry_handle,
         },
         {
             .uuid = &char_hw_stats_uuid.u,
             .access_cb = gatt_svr_access_cb,
             .flags = BLE_GATT_CHR_F_READ,
         },
         {
             .uuid = &char_det_conf_uuid.u,
             .access_cb = gatt_svr_access_cb,
             .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE,
         },
         {
             .uuid = &char_ui_conf_uuid.u,
             .access_cb = gatt_svr_access_cb,
             .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE,
         },
         {
             .uuid = &char_cmd_uuid.u,
             .access_cb = gatt_svr_access_cb,
             .flags = BLE_GATT_CHR_F_WRITE,
         },
         {
             .uuid = &char_spec_req_uuid.u,
             .access_cb = gatt_svr_access_cb,
             .flags = BLE_GATT_CHR_F_WRITE,
         },
         {
             .uuid = &char_spec_data_uuid.u,
             .access_cb = gatt_svr_access_cb, // <-- THE FIX: Added callback
             .flags = BLE_GATT_CHR_F_NOTIFY,
             .val_handle = &spec_data_handle,
         },
         {
             .uuid = &char_pm_cmd_uuid.u,
             .access_cb = gatt_svr_access_cb,
             .flags = BLE_GATT_CHR_F_WRITE,
         },
         {
             .uuid = &char_click_stream_uuid.u,
             .access_cb = gatt_svr_access_cb,
             .flags = BLE_GATT_CHR_F_NOTIFY,
             .val_handle = &click_stream_handle,
         },
         {0} // No more characteristics
     }},
    {0} // No more services
};

// ==========================================================
// 4. Dedicated App Task (Handles Push Notifications)
// ==========================================================
static void ble_app_task(void *pvParameters)
{
    uint8_t telem_buf[7];
    uint8_t spec_buf[512];

    while (1)
    {
        if (ble_device_connected)
        {

            // --- A. Process Pending Spectrum Requests ---
            if (pending_spectrum_req)
            {
                // THE FIX: Dynamically calculate max chunk size based on actual MTU
                uint16_t current_mtu = ble_att_mtu(conn_handle);

                // Subtract 3 bytes for ATT header, and 4 bytes for our custom index/size header
                uint16_t max_channels = (current_mtu - 7) / 4;

                // Hard cap at 125 to protect our 512-byte local spec_buf memory
                if (max_channels > 125)
                    max_channels = 125;
                if (max_channels == 0)
                    max_channels = 1; // Failsafe

                uint16_t channels_sent = 0;
                while (channels_sent < req_len && ble_device_connected)
                {
                    uint16_t chunk_size = req_len - channels_sent;
                    if (chunk_size > max_channels)
                    {
                        chunk_size = max_channels;
                    }

                    uint16_t current_start = req_start_idx + channels_sent;
                    memcpy(&spec_buf[0], &current_start, 2);
                    memcpy(&spec_buf[2], &chunk_size, 2);

                    if (xSemaphoreTake(data_mutex, portMAX_DELAY))
                    {
                        memcpy(&spec_buf[4], &histogram[current_start], chunk_size * 4);
                        xSemaphoreGive(data_mutex);
                    }

                    struct os_mbuf *om = ble_hs_mbuf_from_flat(spec_buf, 4 + (chunk_size * 4));
                    ble_gatts_notify_custom(conn_handle, spec_data_handle, om);

                    channels_sent += chunk_size;
                    vTaskDelay(pdMS_TO_TICKS(15)); // Give NimBLE buffer time to flush
                }
                pending_spectrum_req = false;
            }

            // --- B. Push Live 1Hz Telemetry ---
            if (xSemaphoreTake(data_mutex, pdMS_TO_TICKS(50)))
            {
                memcpy(&telem_buf[0], &CPS, 2);
                memcpy(&telem_buf[2], &equivalent_dose_usvh, 4);
                telem_buf[6] = current_power_status.percentage;
                xSemaphoreGive(data_mutex);

                struct os_mbuf *om = ble_hs_mbuf_from_flat(telem_buf, sizeof(telem_buf));
                ble_gatts_notify_custom(conn_handle, telemetry_handle, om);
            }
        }
        // Run loop at 1 Hz for telemetry heartbeat
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

// ==========================================================
// 5. GAP Callbacks & NimBLE Initialization
// ==========================================================
static int ble_gap_event_cb(struct ble_gap_event *event, void *arg); // Forward declaration

static void start_advertising(void)
{
    uint8_t own_addr_type;

    // 1. Infer the correct address type automatically
    int rc = ble_hs_id_infer_auto(0, &own_addr_type);
    if (rc != 0)
    {
        ESP_LOGE(TAG, "Failed to determine address type");
        return;
    }

    // --- THE NEW FIX: Pack the advertising data ---
    struct ble_hs_adv_fields fields;
    const char *device_name = "ScintiCore";
    memset(&fields, 0, sizeof(fields));

    // Flag it as discoverable
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;

    // Attach the name to the broadcast beacon
    fields.name = (uint8_t *)device_name;
    fields.name_len = strlen(device_name);
    fields.name_is_complete = 1;

    // Tell NimBLE to apply these fields to the active broadcast
    rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0)
    {
        ESP_LOGE(TAG, "Error setting advertisement fields: %d", rc);
        return;
    }
    // ----------------------------------------------

    // 2. Setup Advertisement Parameters
    struct ble_gap_adv_params adv_params = {0};
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;

    // 3. Start Broadcasting
    ble_gap_adv_start(own_addr_type, NULL, BLE_HS_FOREVER, &adv_params, ble_gap_event_cb, NULL);
}

static int ble_gap_event_cb(struct ble_gap_event *event, void *arg)
{
    switch (event->type)
    {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0)
        {
            ble_device_connected = true;
            conn_handle = event->connect.conn_handle;
            ESP_LOGI(TAG, "App Connected!");
        }
        else
        {
            start_advertising(); // Restart if connection fails
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        ble_device_connected = false;
        conn_handle = BLE_HS_CONN_HANDLE_NONE;
        ESP_LOGI(TAG, "App Disconnected. Advertising...");
        start_advertising(); // Restart so phone can reconnect
        break;
    case BLE_GAP_EVENT_MTU:
        ESP_LOGI(TAG, "MTU Negotiated: %d", event->mtu.value);
        break;
    case BLE_GAP_EVENT_ENC_CHANGE:
        ESP_LOGI(TAG, "Link encryption change, status=%d", event->enc_change.status);
        break;
    case BLE_GAP_EVENT_REPEAT_PAIRING:
    {
        // The peer is pairing again although we still hold a bond for it (e.g. the
        // phone lost its half of the bond). Drop our stale record and let it re-pair.
        struct ble_gap_conn_desc desc;
        if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc) == 0)
        {
            ble_store_util_delete_peer(&desc.peer_id_addr);
        }
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    }
    }
    return 0;
}

static void ble_on_sync(void)
{
    // Just kick off advertising. (Device name moved to init)
    start_advertising();
    // ESP_LOGI(TAG, "BLE Host Synced and Advertising");
}

static void nimble_host_task(void *param)
{
    nimble_port_run(); // This blocks forever, handling low-level Bluetooth events
    nimble_port_freertos_deinit();
}

void ble_init_and_start(void)
{
    // 1. Initialize NimBLE Core
    nimble_port_init();

    // 2. Configure Callbacks and Name
    ble_hs_cfg.sync_cb = ble_on_sync;

    // Security: LE Secure Connections "Just Works" bonding (no PIN, no MITM).
    // Always answer SMP Pairing Requests so a phone holding a stale bond can
    // re-pair immediately instead of hitting the 30 s SMP timeout.
    ble_hs_cfg.sm_io_cap = BLE_HS_IO_NO_INPUT_OUTPUT;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

    // Persist bonding keys in NVS (NVS is initialised earlier in app_main) so the
    // WIM keeps its half of the bond across power cycles.
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_store_config_init();

    ble_svc_gap_device_name_set("ScintiCore");

    // 3. Register Services (WITH ERROR CHECKING!)
    int rc = ble_gatts_count_cfg(gatt_svr_svcs);
    if (rc != 0)
    {
        ESP_LOGE(TAG, "Failed to count GATT services, error: %d", rc);
        return;
    }

    rc = ble_gatts_add_svcs(gatt_svr_svcs);
    if (rc != 0)
    {
        ESP_LOGE(TAG, "Failed to add GATT services, error: %d", rc);
        return;
    }

    // 4. Start the internal NimBLE Host Thread
    nimble_port_freertos_init(nimble_host_task);

    // 5. Start our custom Data/Telemetry Thread
    xTaskCreate(ble_app_task, "ble_app_task", 4096, NULL, 5, NULL);
}

// Global handle for the BLE click task
TaskHandle_t ble_click_task_handle = NULL;

static void IRAM_ATTR pulse_isr_handler(void* arg) {
    // 1. Instantly exit if the feature is disabled to save CPU cycles
    if (!current_UI_settings.ble_clicks_enabled) return;

    static uint64_t last_pulse_time = 0;
    uint64_t current_time = esp_timer_get_time();

    // 2. Filter the burst: Only accept a pulse if 3ms (3000us) have passed
    if (current_time - last_pulse_time > 3000) {
        last_pulse_time = current_time;
        
        // 3. Wake up the BLE pushing task
        if (ble_click_task_handle != NULL) {
            BaseType_t xHigherPriorityTaskWoken = pdFALSE;
            vTaskNotifyGiveFromISR(ble_click_task_handle, &xHigherPriorityTaskWoken);
            if (xHigherPriorityTaskWoken) {
                portYIELD_FROM_ISR();
            }
        }
    }
}

void init_pulse_input() {
    gpio_config_t io_conf = {
        .intr_type = GPIO_INTR_POSEDGE, // Trigger on rising edge
        .pin_bit_mask = (1ULL << PULSE_INPUT_PIN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_ENABLE // Assuming active-high pulses
    };
    gpio_config(&io_conf);
    
    gpio_install_isr_service(0);
    gpio_isr_handler_add(PULSE_INPUT_PIN, pulse_isr_handler, NULL);
}

void ble_click_push_task(void *pvParameters) {
    uint8_t click_payload = 1; // Just a dummy byte to trigger the phone's audio
    init_pulse_input();

    while (1) {
        // Block indefinitely until the ISR signals us
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        
        // Double-check connection and toggle state before pushing
        if (ble_device_connected && current_UI_settings.ble_clicks_enabled) {
            struct os_mbuf *om = ble_hs_mbuf_from_flat(&click_payload, 1);
            ble_gatts_notify_custom(conn_handle, click_stream_handle, om);
        }
    }
}