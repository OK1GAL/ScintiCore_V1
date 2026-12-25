#include "header.h"

int UART_IRQ = 0;

void initHW()
{
    gpio_set_function(UART_TX, UART_FUNCSEL_NUM(UART_PORT, UART_TX));
    gpio_set_function(UART_RX, UART_FUNCSEL_NUM(UART_PORT, UART_RX));
    uart_init(UART_PORT, 115200);

    i2c_init(I2C_PORT, 400 * 1000);
    gpio_set_function(I2C_SDA, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SDA);
    gpio_pull_up(I2C_SCL);

    gpio_init(GPIO2);
    gpio_set_dir(GPIO2, 1);

    gpio_init(MUX_A0);
    gpio_set_dir(MUX_A0, 1);
    gpio_init(MUX_A1);
    gpio_set_dir(MUX_A1, 1);
    gpio_init(MUX_A2);
    gpio_set_dir(MUX_A2, 1);

    gpio_init(GPLED0);
    gpio_set_dir(GPLED0, 1);
    gpio_init(GPLED1);
    gpio_set_dir(GPLED1, 1);
    gpio_init(GPLED2);
    gpio_set_dir(GPLED2, 1);
    gpio_init(GPLED3);
    gpio_set_dir(GPLED3, 1);
    gpio_init(BUZZER);
    gpio_set_dir(BUZZER, 1);
    buzzer_PWM_init();
    buzzer_set_freq(1000);
    buzzer_PWM_enable(0);
    gpio_init(VIBRATOR);
    gpio_set_dir(VIBRATOR, 1);
    gpio_init(PULSE_LED);
    gpio_set_dir(PULSE_LED, 1);

    gpio_init(INT);
    gpio_set_dir(INT, 0);
    gpio_init(DETECTOR_RESET);
    gpio_set_dir(DETECTOR_RESET, 1);

    gpio_init(BIAS_DATA);
    gpio_set_dir(BIAS_DATA, 1);
    gpio_init(BIAS_CLK);
    gpio_set_dir(BIAS_CLK, 1);
    gpio_init(BIAS_SYNC);
    gpio_set_dir(BIAS_SYNC, 1);
    gpio_init(BIAS_NSHDN);
    gpio_set_dir(BIAS_NSHDN, 1);

    gpio_init(SIPM_LED);
    gpio_set_dir(SIPM_LED, 1);
    gpio_init(STATUS_LED);
    gpio_set_dir(STATUS_LED, 1);

    adc_init();
    adc_gpio_init(PEAK_ADC_PIN);
    adc_gpio_init(RAW_SIGNAL_ADC_PIN);
    adc_gpio_init(MUX_ADC_PIN);

    gpio_put(MUX_A0, 0);
    gpio_put(MUX_A1, 0);
    gpio_put(MUX_A2, 0);
    gpio_put(GPLED0, 1);
    gpio_put(GPLED1, 1);
    gpio_put(GPLED2, 1);
    gpio_put(GPLED3, 1);
    gpio_put(VIBRATOR, 0);
    gpio_put(PULSE_LED, 0);
    gpio_put(DETECTOR_RESET, 0);
    gpio_put(BIAS_NSHDN, 0);
    gpio_put(BIAS_DATA, 0);
    gpio_put(BIAS_CLK, 0);
    gpio_put(BIAS_SYNC, 1);
    gpio_put(SIPM_LED, 0);
    gpio_put(STATUS_LED, 0);

    uart_init(UART_PORT, BAUD_RATE);
    uart_set_hw_flow(UART_PORT, 0, 0);
    uart_set_format(UART_PORT, DATA_BITS, STOP_BITS, PARITY);
    uart_set_fifo_enabled(UART_PORT, 0);
    UART_IRQ = UART_PORT == uart0 ? UART0_IRQ : UART1_IRQ;
    irq_set_exclusive_handler(UART_IRQ, uart_rx_irq_handler);
    irq_set_enabled(UART_IRQ, 1);
    uart_set_irq_enables(UART_PORT, 1, 0);

    busy_wait_ms(100);
    gpio_put(GPLED0, 0);
    gpio_put(GPLED1, 0);
    gpio_put(GPLED2, 0);
    gpio_put(GPLED3, 0);

    uint8_t dump = 0;
    if (i2c_read_blocking(I2C_PORT, TEMP_ADDR, &dump, 1, false))
    {
        internal_errors = bit_clear(internal_errors, 3);
    }
    if (i2c_read_blocking(I2C_PORT, SIPM_MEM_ADDR, &dump, 1, false))
    {
        internal_errors = bit_clear(internal_errors, 0);
    }
    if (i2c_read_blocking(I2C_PORT, MEAS_MEM_ADDR, &dump, 1, false))
    {
        internal_errors = bit_clear(internal_errors, 5);
    }
}

void irq_callback(uint gpio, uint32_t events)
{
    switch (gpio)
    {
    case INT:
        detector_irq_handler();
        break;

    default:
        break;
    }
}

void disable_all_interrupts()
{
    gpio_set_irq_enabled_with_callback(INT, GPIO_IRQ_EDGE_RISE, false, &irq_callback);
    irq_set_enabled(UART_IRQ, 0);
}

void enable_all_interrupts()
{
    gpio_set_irq_enabled_with_callback(INT, GPIO_IRQ_EDGE_RISE, true, &irq_callback);
    irq_set_enabled(UART_IRQ, 1);
}

void set_ADC_input(uint8_t input)
{
    gpio_put(MUX_A0, input & 0x1);
    gpio_put(MUX_A1, (input >> 1) & 0x1);
    gpio_put(MUX_A2, (input >> 2) & 0x1);
}

uint64_t vibrate_duration = 0;
uint64_t vibrate_begin_time = 0;
void vibrate(uint64_t duration_us)
{
    if (current_meas_config.vibrator_en)
    {
        vibrate_duration = duration_us;
        gpio_put(VIBRATOR, 1);
        vibrate_begin_time = time_us_64();
    }
}

void handle_vibrator()
{
    if ((time_us_64() > vibrate_begin_time + vibrate_duration) && gpio_get(VIBRATOR))
    {
        gpio_put(VIBRATOR, 0);
    }
}

// Fast interrupt sync flag
volatile bool geiger_click_pending = false;

void pulse_led(uint64_t duration_us)
{
    // We ignore duration_us because a 4kHz resonant click requires fixed timing.
    // This ISR now executes in just a few nanoseconds!
    if (current_meas_config.click_enable)
    {
        geiger_click_pending = true; 
    }
}

void handle_pulse_led()
{
    static bool is_clicking = false;
    static uint32_t last_toggle_time = 0;
    static int toggle_count = 0;
    static bool pin_state = false;

    // State 1: Idle, waiting for the ISR to trigger a click
    if (!is_clicking)
    {
        if (geiger_click_pending)
        {
            geiger_click_pending = false; // Clear the interrupt flag
            is_clicking = true;
            toggle_count = 0;
            pin_state = true;
            
            gpio_put(PULSE_LED, 1);       // First high edge
            last_toggle_time = time_us_32();
        }
    }
    // State 2: Non-blockingly oscillating the pin at 4kHz
    else
    {
        // 125us interval = 4kHz half-cycle
        if ((time_us_32() - last_toggle_time) >= 125)
        {
            pin_state = !pin_state;
            gpio_put(PULSE_LED, pin_state);
            last_toggle_time = time_us_32();
            toggle_count++;

            // 10 toggles = 5 full high/low cycles to wake PAM & ring piezo
            if (toggle_count >= 10)
            {
                gpio_put(PULSE_LED, 0);   // Ensure pin ends completely LOW
                is_clicking = false;      // Click complete, return to idle
            }
        }
    }
}

uint buzzer_slice_num = 0;
pwm_config buzzer_pwm_config;
void buzzer_PWM_init()
{
    gpio_set_function(BUZZER, GPIO_FUNC_PWM);
    buzzer_slice_num = pwm_gpio_to_slice_num(BUZZER);
    // pwm_config_set_clkdiv_mode(&buzzer_pwm_config,PWM_DIV_B_HIGH);
    // pwm_config_set_clkdiv(&buzzer_pwm_config,125000);
    // pwm_set_wrap(buzzer_slice_num,4)
    pwm_set_clkdiv(buzzer_slice_num, 31.25);
    pwm_set_wrap(buzzer_slice_num, 4000);
    pwm_set_chan_level(buzzer_slice_num, pwm_gpio_to_channel(BUZZER), 2000);
    pwm_set_enabled(buzzer_slice_num, 1);
}

uint8_t buzzer_PWM_state = 0;
void buzzer_PWM_enable(uint8_t enable)
{
    pwm_set_enabled(buzzer_slice_num, enable);
    buzzer_PWM_state = enable;
}
// frequency range 130 < f < 30000
void buzzer_set_freq(float frequency)
{
    float divider = PWM_CLK / frequency;
    pwm_set_clkdiv(buzzer_slice_num, divider);
}

uint64_t buzzer_duration = 0;
uint64_t buzzer_begin_time = 0;
void set_buzzer(uint64_t duration_us)
{
    if (current_meas_config.buzzer_en)
    {
        buzzer_duration = duration_us;
        buzzer_PWM_enable(1);
        buzzer_begin_time = time_us_64();
    }
}

void handle_buzzer()
{
    if ((time_us_64() > buzzer_begin_time + buzzer_duration) && buzzer_PWM_state)
    {
        buzzer_PWM_enable(0);
    }
}

uint16_t read_INT_level()
{
    uint32_t value = 0;
    set_ADC_input(MUX_INT_V_INPUT);
    adc_select_input(MUX_ADC_CHANNEL);
    return adc_read();
}

void buzzer_enable(uint8_t en)
{
    if (en == 0)
    {
        current_meas_config.buzzer_en = 0;
        write_eeprom_single_uint8(MEAS_DESTINATION, MEAS_BUZZER_EN_ADDR, 0);
    }
    else
    {
        current_meas_config.buzzer_en = 1;
        write_eeprom_single_uint8(MEAS_DESTINATION, MEAS_BUZZER_EN_ADDR, 1);
    }
}

void vibrator_enable(uint8_t en)
{
    if (en == 0)
    {
        current_meas_config.vibrator_en = 0;
        write_eeprom_single_uint8(MEAS_DESTINATION, MEAS_VIBRATOR_EN_ADDR, 0);
    }
    else
    {
        current_meas_config.vibrator_en = 1;
        write_eeprom_single_uint8(MEAS_DESTINATION, MEAS_VIBRATOR_EN_ADDR, 1);
    }
}

void LEDs_enable(uint8_t en)
{
    if (en == 0)
    {
        current_meas_config.LEDs_en = 0;
        write_eeprom_single_uint8(MEAS_DESTINATION, MEAS_LEDS_STATE_ADDR, 0);
    }
    else
    {
        current_meas_config.LEDs_en = 1;
        write_eeprom_single_uint8(MEAS_DESTINATION, MEAS_LEDS_STATE_ADDR, 1);
    }
}

void clicks_enable(uint8_t en)
{
    if (en == 0)
    {
        current_meas_config.click_enable = 0;
    }
    else
    {
        current_meas_config.click_enable = 1;
    }
}