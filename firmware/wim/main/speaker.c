#include "header.h"

static const char *TAG = "SPEAKER_DRV";

// Internal helper to pull monotonic system uptime clock ticks in milliseconds
static uint32_t get_tick_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

void Speaker_Init(Speaker_Handle_t *hspk)
{
    // 1. Initialize Gain Controller Pin GPIOs if mapped out
    gpio_config_t io_conf = {
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE};

    uint64_t pin_mask = 0;
    if (hspk->en1_pin != GPIO_NUM_NC)
        pin_mask |= (1ULL << hspk->en1_pin);
    if (hspk->en2_pin != GPIO_NUM_NC)
        pin_mask |= (1ULL << hspk->en2_pin);

    if (pin_mask != 0)
    {
        io_conf.pin_bit_mask = pin_mask;
        gpio_config(&io_conf);
    }

    // Default amplifier levels to mute
    Speaker_SetMode(hspk, SPEAKER_MODE_OFF);

    // 2. Configure the LEDC Timer infrastructure
    ledc_timer_config_t ledc_timer_cfg = {
        .speed_mode = hspk->speed_mode,
        .timer_num = hspk->ledc_timer,
        .duty_resolution = LEDC_TIMER_10_BIT, // 10-bit configuration (Range: 0-1023)
        .freq_hz = 1000,                      // Initial baseline frequency initialization
        .clk_cfg = LEDC_AUTO_CLK};
    ESP_ERROR_CHECK(ledc_timer_config(&ledc_timer_cfg));

    // 3. Configure the LEDC PWM Output Channel
    ledc_channel_config_t ledc_chan_cfg = {
        .speed_mode = hspk->speed_mode,
        .channel = hspk->ledc_channel,
        .timer_sel = hspk->ledc_timer,
        .intr_type = LEDC_INTR_DISABLE,
        .gpio_num = SPEAKER_PIN,
        .duty = (uint8_t)(!current_UI_settings.click_enable) * 100, // Explicitly boot completely silenced
        .hpoint = 0};
    ESP_ERROR_CHECK(ledc_channel_config(&ledc_chan_cfg));

    ledc_stop(hspk->speed_mode, hspk->ledc_channel, !current_UI_settings.click_enable);

    hspk->beepState = BEEP_STATE_IDLE;
    ESP_LOGI(TAG, "Speaker Engine LEDC Peripheral Mapping Complete.");
}

void Speaker_SetMode(Speaker_Handle_t *hspk, SpeakerMode_t mode)
{
    hspk->currentMode = mode;

    int level_en1 = 0;
    int level_en2 = 0;

    switch (mode)
    {
    case SPEAKER_MODE_OFF:
        level_en1 = 0;
        level_en2 = 0;
        break;
    case SPEAKER_MODE_LOW:
        level_en1 = 0;
        level_en2 = 1;
        break;
    case SPEAKER_MODE_MID:
        level_en1 = 1;
        level_en2 = 0;
        break;
    case SPEAKER_MODE_HIGH:
        level_en1 = 1;
        level_en2 = 1;
        break;
    default:
        level_en1 = 1;
        level_en2 = 1;
        hspk->currentMode = SPEAKER_MODE_HIGH;
        break;
    }

    if (hspk->en1_pin != GPIO_NUM_NC)
        gpio_set_level(hspk->en1_pin, level_en1);
    if (hspk->en2_pin != GPIO_NUM_NC)
        gpio_set_level(hspk->en2_pin, level_en2);
}

SpeakerMode_t Speaker_GetMode(Speaker_Handle_t *hspk)
{
    return hspk->currentMode;
}

void Speaker_PlayTone(Speaker_Handle_t *hspk, uint32_t frequency)
{
    if (!current_UI_settings.beep_enabled)
        return;

    if (frequency == 0)
    {
        Speaker_Stop(hspk);
        return;
    }

    // Set output frequency directly via hardware registers
    ledc_set_freq(hspk->speed_mode, hspk->ledc_timer, frequency);

    // Calculate square-wave balanced 50% duty resolution context (10-bit = 1024 -> half is 512)
    ledc_set_duty(hspk->speed_mode, hspk->ledc_channel, 512);
    ledc_update_duty(hspk->speed_mode, hspk->ledc_channel);
}

void Speaker_Stop(Speaker_Handle_t *hspk)
{
    // Force target duty cycle registers back down to absolute zero
    ledc_set_duty(hspk->speed_mode, hspk->ledc_channel, 0);
    ledc_update_duty(hspk->speed_mode, hspk->ledc_channel);
    ledc_stop(hspk->speed_mode, hspk->ledc_channel, !current_UI_settings.click_enable);
    hspk->beepState = BEEP_STATE_IDLE;
}

void Speaker_StartSingleBeep(Speaker_Handle_t *hspk, uint32_t frequency, uint32_t duration_ms)
{
    if (!current_UI_settings.beep_enabled)
        return;

    hspk->targetFrequency = frequency;
    hspk->duration1 = duration_ms;
    hspk->stateStartTime = get_tick_ms();
    hspk->beepState = BEEP_STATE_SINGLE_ON;

    Speaker_PlayTone(hspk, frequency);
}

void Speaker_StartDoubleBeep(Speaker_Handle_t *hspk, uint32_t frequency, uint32_t beep_duration_ms, uint32_t gap_duration_ms)
{
    if (!current_UI_settings.beep_enabled)
        return;

    hspk->targetFrequency = frequency;
    hspk->duration1 = beep_duration_ms;
    hspk->gapDuration = gap_duration_ms;
    hspk->duration2 = beep_duration_ms;
    hspk->stateStartTime = get_tick_ms();
    hspk->beepState = BEEP_STATE_DOUBLE_ON1;

    Speaker_PlayTone(hspk, frequency);
}

void Speaker_StartTwoToneBeep(Speaker_Handle_t *hspk, uint32_t freq1, uint32_t duration1_ms, uint32_t gap_ms, uint32_t freq2, uint32_t duration2_ms)
{
    if (!current_UI_settings.beep_enabled)
        return;

    hspk->targetFrequency1 = freq1;
    hspk->duration1 = duration1_ms;
    hspk->gapDuration = gap_ms;
    hspk->targetFrequency2 = freq2;
    hspk->duration2 = duration2_ms;

    hspk->stateStartTime = get_tick_ms();
    hspk->beepState = BEEP_STATE_TWOTONE_ON1;

    Speaker_PlayTone(hspk, freq1);
}

void Speaker_StartAlarm(Speaker_Handle_t *hspk, uint16_t freq1, uint32_t duration1_ms, uint16_t freq2, uint32_t duration2_ms)
{
    if (!current_UI_settings.beep_enabled)
        return;

    hspk->targetFrequency = freq1;
    hspk->duration1 = duration1_ms;
    hspk->targetFrequency2 = freq2;
    hspk->duration2 = duration2_ms;

    hspk->stateStartTime = get_tick_ms();
    hspk->beepState = BEEP_STATE_ALARM_ON1;

    Speaker_SetMode(hspk, SPEAKER_MODE_HIGH);
    Speaker_PlayTone(hspk, freq1);
}

void Speaker_Update(Speaker_Handle_t *hspk)
{
    if (hspk->beepState == BEEP_STATE_IDLE)
    {
        return;
    }

    uint32_t now = get_tick_ms();
    uint32_t elapsed = now - hspk->stateStartTime;

    switch (hspk->beepState)
    {
    case BEEP_STATE_SINGLE_ON:
        if (elapsed >= hspk->duration1)
        {
            Speaker_Stop(hspk);
        }
        break;

    case BEEP_STATE_DOUBLE_ON1:
        if (elapsed >= hspk->duration1)
        {
            Speaker_Stop(hspk);
            hspk->stateStartTime = now;
            hspk->beepState = BEEP_STATE_DOUBLE_GAP;
        }
        break;

    case BEEP_STATE_DOUBLE_GAP:
        if (elapsed >= hspk->gapDuration)
        {
            Speaker_PlayTone(hspk, hspk->targetFrequency);
            hspk->stateStartTime = now;
            hspk->beepState = BEEP_STATE_DOUBLE_ON2;
        }
        break;

    case BEEP_STATE_DOUBLE_ON2:
        if (elapsed >= hspk->duration2)
        {
            Speaker_Stop(hspk);
        }
        break;

    case BEEP_STATE_TWOTONE_ON1:
        if (elapsed >= hspk->duration1)
        {
            Speaker_Stop(hspk);
            hspk->stateStartTime = now;
            hspk->beepState = BEEP_STATE_TWOTONE_GAP;
        }
        break;

    case BEEP_STATE_TWOTONE_GAP:
        if (elapsed >= hspk->gapDuration)
        {
            Speaker_PlayTone(hspk, hspk->targetFrequency2);
            hspk->stateStartTime = now;
            hspk->beepState = BEEP_STATE_TWOTONE_ON2;
        }
        break;

    case BEEP_STATE_TWOTONE_ON2:
        if (elapsed >= hspk->duration2)
        {
            Speaker_Stop(hspk);
        }
        break;

    case BEEP_STATE_ALARM_ON1:
        if (elapsed >= hspk->duration1)
        {
            Speaker_PlayTone(hspk, hspk->targetFrequency2);
            hspk->stateStartTime = now;
            hspk->beepState = BEEP_STATE_ALARM_ON2;
        }
        break;

    case BEEP_STATE_ALARM_ON2:
        if (elapsed >= hspk->duration2)
        {
            Speaker_PlayTone(hspk, hspk->targetFrequency);
            hspk->stateStartTime = now;
            hspk->beepState = BEEP_STATE_ALARM_ON1;
        }
        break;

    default:
        Speaker_Stop(hspk);
        break;
    }
}