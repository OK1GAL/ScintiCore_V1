#ifndef __HEADER__
#define __HEADER__

#include <stdio.h>
#include <string.h>          // FIX: Fixes implicit declaration of 'memset', 'memcpy', 'strlen'
#include "math.h"

// FreeRTOS
#include "freertos/FreeRTOS.h" // Note lowercase directory 'freertos/' is standard practice
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/queue.h"    // FIX: Fixes unknown type 'QueueHandle_t'

// ESP-IDF Drivers & Core
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_log.h"           // FIX: Fixes missing 'ESP_LOGW'
#include "esp_check.h"         // FIX: Fixes missing 'ESP_ERROR_CHECK'

#include "driver/i2c_master.h"  // Modern I2C Master API (v6.0+)
#include "esp_adc/adc_oneshot.h" // Modern ADC Oneshot API
#include "driver/ledc.h"      // LEDC driver for PWM/Speaker

#include "nvs_flash.h"
#include "nvs.h"

// NimBLE Includes
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "esp_mac.h"


//IO definitions
#define BAT_ADC_PIN 0       //analog input
#define DISP_PSU_EN_PIN 1   //digital output
#define STATUS_LED_PIN 2    //digital output
#define BTN_MID_PIN 3       //digital input
#define USB_V_PRESENT_PIN 4 //digital input
#define PON_PIN 5           //digital output
#define I2C_SDA_PIN 6       //I2C
#define I2C_SCL_PIN 7       //I2C
#define BB_3V3_PGOOD_PIN 15 //digital input
#define BB_5V_EN_PIN 18     //digital putput
#define BB_5V_PGOOD_PIN 19  //digital input
#define DETECTOR_TX_PIN 21  //UART
#define DETECTOR_RX_PIN 20  //UART
#define PULSE_INPUT_PIN 22    //digital input
#define SPEAKER_PIN 23      //PWM output

#define DETECTOR_UART UART_NUM_1

// Initialize basic GPIO inputs and outputs (LEDs, Buttons, Enables)
esp_err_t io_init_general_gpio(void);

// Initialize Power-On latch and Power-Good sensing pins
esp_err_t io_init_power_management(void);

// Initialize the I2C Master Bus
esp_err_t io_init_i2c_bus(void);

// Initialize the Speaker PWM (LEDC Periph)
esp_err_t io_init_speaker_pwm(void);

// data donverters

typedef union
{
    float f;
    uint8_t b[4];
} float_converter_t;

//--------------Detector--------------//

#define DETECTOR_VIBRATOR_MASK 0x1
#define DETECTOR_BUZZER_MASK 0x2

extern SemaphoreHandle_t click_enable_semaphore;

typedef struct
{
    int buzzer;
    int vibrator;
    float en_mult;
    int en_offset;
    float temp;
    float bias;
    int type;
    int indicator_divider;
} detector_config_t;

typedef struct
{
    uint64_t sum_CPS;
    double sum_equivalent_dose;
    float sum_temperature;
    uint32_t num_of_samples;
    uint8_t is_measuring;
} detector_log_measurements_t;


typedef enum {
    DET_BAUD_9600   = 0,
    DET_BAUD_57600  = 1,
    DET_BAUD_115200 = 2,
    DET_BAUD_921600 = 3,
    DET_BAUD_2M     = 4
} det_baud_idx_t;

extern const char *detector_type_enum[];

void DetectorInit();
int get_detector_status();
uint8_t set_header(const char *header);
void transmit_buffer(uint16_t size);
uint16_t DetectorReadCPS();
uint8_t sipm_rx_compare_command(const char *command);
void ReadNextHistogramBlock(uint8_t _maxblock);
uint16_t DetectorReadHistogramFast(uint8_t _blocknum);
void detector_refresh_task(void *pvParameters);
void DetectorRequestClearHistogram();
uint8_t DetectorReadPeripheral(uint8_t _phymask);
uint8_t DetectorSetPeripheral(uint8_t _phymask, uint8_t _state);
uint8_t DetectorSetEnergyMultiplier(float multiplier);
float DetectorReadEnergyMultiplier();
uint8_t DetectorSetEnergyOffset(uint16_t offset);
uint16_t DetectorReadEnergyOffset();
uint8_t DetectorReadType();
void DetectorRequestWriteEnMultOffset(float _en_mult_update, int _en_off_update);
void DetectorRequestWriteIndicatorDivider(uint16_t divider);

extern uint32_t histogram[4096];
extern uint16_t CPS;
extern float equivalent_dose_usvh;
extern float detector_temperature;
extern uint16_t last200cps[200];

extern double live_total_dose;

extern const detector_config_t default_det_conf;
extern detector_config_t current_det_conf;

extern detector_log_measurements_t detector_log_measurements;


//--------------SH1107----------------//
#define SH1107_I2C_ADDR    0x3C  // Base 7-bit I2C address

typedef enum {
    SH1107_ROT_0 = 0,
    SH1107_ROT_90
} SH1107_Rotation_t;

typedef struct {
    i2c_master_dev_handle_t i2c_dev; // ESP-IDF I2C Device handle
    gpio_num_t en_pin;              // Power enable GPIO pin
    gpio_num_t reset_pin;           // Hardware reset GPIO pin
    uint8_t width;
    uint8_t height;
    uint8_t offset;
    SH1107_Rotation_t rotation;
    uint8_t *buffer;
    uint16_t bufferSize;
} SH1107_Handle_t;

extern SH1107_Handle_t display_dev;
// API Functions
esp_err_t SH1107_Init(SH1107_Handle_t *dev);
void SH_set_VDISP_power(SH1107_Handle_t *dev, bool power_state);
void SH1107_Clear(SH1107_Handle_t *dev);
void SH1107_DrawPixel(SH1107_Handle_t *dev, uint8_t x, uint8_t y, bool color);
void SH1107_Update(SH1107_Handle_t *dev);
void SH1107_SoftwareSleep(SH1107_Handle_t *dev);
void SH1107_SoftwareWakeup(SH1107_Handle_t *dev);

//--------------Graphics--------------//

// Fallbacks for missing math/font constants
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#ifndef LCD_ASCII_OFFSET
#define LCD_ASCII_OFFSET ' '
#endif

// Monochrome semantic color mappings
#define OLED_COLOR_BLACK 0
#define OLED_COLOR_WHITE 1

// External font declaration (Ensure this matches your existing font file)
extern const char FontBasic[];

// Bitmaps
extern const uint16_t locked_bitmap[16];
extern const uint16_t unlocked_bitmap[16];
extern const uint16_t trigger_bitmap[16];
extern const uint16_t blank_bitmap[16];
extern const uint8_t ble_icon_bitmap[8];

// Core Drawing API
void GF_DrawPixel(SH1107_Handle_t *dev, int16_t x, int16_t y, bool color);
void GF_DrawHLine(SH1107_Handle_t *dev, int16_t x, int16_t y, uint8_t length, bool color);
void GF_DrawVLine(SH1107_Handle_t *dev, int16_t x, int16_t y, uint8_t length, bool color);
void GF_DrawRect(SH1107_Handle_t *dev, int16_t x, int16_t y, int16_t width, int16_t height, bool color);
void GF_DrawFillRect(SH1107_Handle_t *dev, int16_t x, int16_t y, int16_t width, int16_t height, bool color);

// Text & Assets
void GF_DrawChar(SH1107_Handle_t *dev, int16_t x, int16_t y, uint8_t c, bool color, bool bgcolor, uint8_t size);
void GF_DrawText(SH1107_Handle_t *dev, int16_t x, int16_t y, const char *text, bool color, bool bgcolor, uint8_t size);
void GF_DrawBitmap16x16(SH1107_Handle_t *dev, int16_t x, int16_t y, const uint16_t bitmap[], bool color, bool bgcolor);
void GF_DrawBitmap8x8(SH1107_Handle_t *dev, int16_t x, int16_t y, const uint8_t bitmap[], bool color, bool bgcolor);

// Advanced UI Elements
void GF_DrawArc(SH1107_Handle_t *dev, int16_t xcenter, int16_t ycenter, int radius, float startangle, float stopangle, bool color, uint8_t linewidth);
void GF_DrawGauge(SH1107_Handle_t *dev, int16_t xcenter, int16_t ycenter, int radius, float startangle, float endangle, float valueangle, bool color, bool bgcolor, uint8_t linewidth);
void GF_DrawBarGraphVU(SH1107_Handle_t *dev, int16_t x, int16_t y, int16_t height, int16_t width, int16_t value, bool color, bool bgcolor, bool framecolor);
void GF_DrawHBargraph(SH1107_Handle_t *dev, int16_t x, int16_t y, int16_t width, int16_t height, int16_t maxvalue, int16_t value, bool bgcolor, bool framecolor, bool barcolor);

// Logging System
void GF_LogNewLine(const char *text);
void GF_DrawLog(SH1107_Handle_t *dev);
void GF_LogAndDraw(SH1107_Handle_t *dev, const char *text);

void GF_ScaleHistogram(const uint32_t *hist_in, uint8_t *heights_out, bool log_mode);
void GF_DrawCPSChart(SH1107_Handle_t *dev, int16_t x, int16_t y, int16_t width, int16_t height, const uint16_t *data, uint16_t data_size);


void GF_DrawTextInvert(SH1107_Handle_t *dev, int16_t x, int16_t y, const char *text, uint8_t size);
//--------------Menu------------------//

typedef struct{
    bool beep_enabled;
    bool click_enable;
    bool histogram_log;
    bool display_sleep;
    bool ble_clicks_enabled;
}user_UI_settings_t;

extern user_UI_settings_t current_UI_settings;

typedef enum {
    ITEM_SUBMENU,
    ITEM_COMMAND,
    ITEM_TOGGLE
} MenuItemType;

struct Menu;

typedef struct MenuItem {
    const char *text;
    MenuItemType type;
    bool *toggle_variable;
    void (*action)(void);
    void (*callback_on)(void);
    void (*callback_off)(void);
    struct Menu *target_submenu;
} MenuItem;

typedef struct Menu {
    const char *title;
    MenuItem *items;
    uint8_t item_count;
    uint8_t cursor_position;
    struct Menu *parent;
} Menu;

// Public Library API
void Menu_Init(Menu* mainMenu);
void Menu_ProcessDown(void);
void Menu_ProcessEnter(void);
void Menu_ProcessBack(void);

// Helper functions for rendering
Menu* Menu_GetCurrentMenu(void);
uint8_t Menu_GetCursorPosition(void);
void Menu_GetItemText(const MenuItem* item, char* out_buffer, size_t max_len);

//--------------Buttons---------------//

typedef enum {
    BUTTON_RELEASED = 0,
    BUTTON_PRESSED
} ButtonState_t;

typedef enum {
    BUTTON_EVENT_NONE = 0,
    BUTTON_EVENT_SINGLE_CLICK,
    BUTTON_EVENT_DOUBLE_CLICK,
    BUTTON_EVENT_LONG_PRESS,      // 1 Second
    BUTTON_EVENT_SHUTDOWN_PRESS   // 10 Seconds
} ButtonEvent_t;

typedef struct {
    gpio_num_t pin;                 // ESP-IDF pin configuration type (e.g. GPIO_NUM_0)
    bool inverted;                  // true if active low (pull-up), false if active high
    uint32_t debounceDelay;         // Time in ms
    
    // Internal State Variables
    ButtonState_t lastState;
    uint32_t lastDebounceTime;
    uint32_t pressStartTime;
    uint32_t lastReleaseTime;
    uint8_t clickCount;
    bool longPressFired;
    bool shutdownFired;
} Button_t;

// API
void Button_Init(Button_t *btn);
ButtonState_t Button_GetState(Button_t *btn);
bool Button_WasPressed(Button_t *btn); // Useful for "trigger" logic
void Button_Init(Button_t *btn);
ButtonEvent_t Button_Process(Button_t *btn);

//--------------UI--------------------//

typedef enum {
    UI_MODE_DASHBOARD = 0,
    UI_MODE_HISTOGRAM,
    UI_MODE_CPS_GRAPH,
    UI_MODE_MENU,
    UI_MODE_TOGGLE_EDIT,
    UI_MODE_INFO,
    UI_MODE_SHUTDOWN
} UIMode_t;

// Expose periodic execution handle to app_main loops
void UI_Init(SH1107_Handle_t *dev);
void UI_Periodic_Handler(void);
void UI_Button_Down(void);
void UI_Button_Enter(void);
void UI_Button_Back(void);
UIMode_t UI_getMode(void);

void vUserInterfaceTask(void *pvParameters);

//--------------Power mgmnt-----------//

typedef struct {
    float battery_voltage;
    uint8_t percentage;
    uint8_t USB_connected;
}power_status_t;

extern power_status_t current_power_status;

// Define clear, readable power states
typedef enum {
    PM_STATE_OFF = 0,
    PM_STATE_GO_TO_OFF,
    PM_STATE_LOW_POWER,
    PM_STATE_ACTIVE
} PM_State_t;

// Configuration structure for initialization
typedef struct {
    PM_State_t initial_state;
    uint32_t inactivity_timeout_ms;   // Set to 0 to disable auto-low-power
    gpio_num_t pon_pin;               // Main system power-on peripheral rail control pin
    adc_oneshot_unit_handle_t adc_handle; // Handle to initialized ADC unit
    adc_channel_t adc_channel;        // ADC channel mapped to the battery divider node
} PM_Config_t;

// API functions
void PM_Init(const PM_Config_t *config, SH1107_Handle_t *disp);
void PM_Periodic_Handler(void);
void PM_SetState(PM_State_t new_state);
PM_State_t PM_GetState(void);

/**
 * @brief Resets the inactivity timer. Call this inside button press 
 * handlers or event tasks to keep the device awake.
 */
void PM_FeedActivity(void);

float PM_GetBatteryVoltage(void);
uint8_t PM_GetBatteryPercentage(void);

uint32_t PM_GetShutdownTimeLeftMs(void);

/**
 * @brief Call first thing in app_main(). If the board was just powered up by
 * plugging in USB (power-on reset with VBUS present and no button wake), the
 * device must stay off: this enters soft-off and does not return.
 */
void PM_BootCheck(void);

/**
 * @brief Soft power-off for when USB keeps +VDD alive (the PON latch cannot
 * cut it). Shuts down the switchable rails and enters deep sleep, waking only
 * on the power button. Does not return.
 */
void PM_EnterSoftOff(void);

void PM_task(void *pvParameters);

//--------------Speaker---------------//

typedef enum {
    SPEAKER_MODE_OFF = 0,
    SPEAKER_MODE_LOW,
    SPEAKER_MODE_MID,
    SPEAKER_MODE_HIGH
} SpeakerMode_t;

typedef enum {
    BEEP_STATE_IDLE = 0,
    BEEP_STATE_SINGLE_ON,
    BEEP_STATE_DOUBLE_ON1,
    BEEP_STATE_DOUBLE_GAP,
    BEEP_STATE_DOUBLE_ON2,
    BEEP_STATE_TWOTONE_ON1,  
    BEEP_STATE_TWOTONE_GAP,  
    BEEP_STATE_TWOTONE_ON2,   
    BEEP_STATE_ALARM_ON1,
    BEEP_STATE_ALARM_ON2
} BeepState_t;

typedef struct {
    gpio_num_t en1_pin;              // Gain control pin 1 (Set to GPIO_NUM_NC if unused)
    gpio_num_t en2_pin;              // Gain control pin 2 (Set to GPIO_NUM_NC if unused)
    ledc_mode_t speed_mode;          // LEDC speed mode (Typically LEDC_LOW_SPEED_MODE)
    ledc_channel_t ledc_channel;      // LEDC hardware channel assignment (e.g., LEDC_CHANNEL_0)
    ledc_timer_t ledc_timer;          // LEDC hardware timer assignment (e.g., LEDC_TIMER_0)
    SpeakerMode_t currentMode;

    // Non-blocking state tracker
    BeepState_t beepState;
    uint32_t stateStartTime;
    uint32_t duration1;
    uint32_t gapDuration;
    uint32_t duration2;
    uint32_t targetFrequency;

    uint32_t targetFrequency1;
    uint32_t targetFrequency2;
} Speaker_Handle_t;

extern Speaker_Handle_t buzzer;

// API Functions
void Speaker_Init(Speaker_Handle_t *hspk);
void Speaker_SetMode(Speaker_Handle_t *hspk, SpeakerMode_t mode);
void Speaker_PlayTone(Speaker_Handle_t *hspk, uint32_t frequency);
void Speaker_Stop(Speaker_Handle_t *hspk);
SpeakerMode_t Speaker_GetMode(Speaker_Handle_t *hspk);

void Speaker_StartSingleBeep(Speaker_Handle_t *hspk, uint32_t frequency, uint32_t duration_ms);
void Speaker_StartDoubleBeep(Speaker_Handle_t *hspk, uint32_t frequency, uint32_t beep_duration_ms, uint32_t gap_duration_ms);
void Speaker_StartTwoToneBeep(Speaker_Handle_t *hspk, uint32_t freq1, uint32_t duration1_ms, uint32_t gap_ms, uint32_t freq2, uint32_t duration2_ms);
void Speaker_StartAlarm(Speaker_Handle_t *hspk, uint16_t freq1, uint32_t duration1_ms, uint16_t freq2, uint32_t duration2_ms);
void Speaker_Update(Speaker_Handle_t *hspk);


//--------------NVS-------------------//

esp_err_t NVS_Config_Init(void);
void NVS_Config_Load(user_UI_settings_t *settings);
void NVS_Config_Save(const user_UI_settings_t *settings);


//--------------BLE-------------------//
extern void clear_histogram_callback(void);
extern SemaphoreHandle_t data_mutex; // Ensure this is created in main.c

// --- BLE Globals ---
extern bool ble_device_connected;

// --- Function Prototypes ---
void ble_init_and_start(void);

extern TaskHandle_t ble_click_task_handle;
void ble_click_push_task(void *pvParameters);

#endif