#include "header.h"

uint32_t internal_errors = 0xff;

sipm_config current_sipm_config = {
    .carier_id = 0,
    .detector_type = 0,
    .typical_breakdown = 5000000,
    .max_bias = 30000000,
    .tempco = 0,
    .overvoltage = 1000000,
    .default_bias_temp = 25000,
    .bias_corr_interval = 10000000,
    .energy_offset = 0,
    .energy_mult = 1,
    .intrinsic_kevs = 0};

meas_config current_meas_config = {
    .board_id = 0,
    .buzzer_en = 0,
    .vibrator_en = 0,
    .debug_mask = 0xffffffffffffffff,
    .debug_print_en = 1,
    .LEDs_en = 1,
    .indicator_cps_divder = 100,
    .click_enable = 1};

void core1_entry()
{
    gpio_set_irq_enabled_with_callback(INT, GPIO_IRQ_EDGE_RISE, true, &irq_callback);
    init_hw_pulse_counter();
    while (1)
    {
        handle_detector();
        handle_pulse_led();
    }
}

uint8_t console_opened = 0;
int main()
{
    stdio_init_all();
    initHW();
    busy_wait_ms(500);
    load_config_from_eeprom();
    init_detector_kev();
    setBIASvoltageuV(current_sipm_config.typical_breakdown + current_sipm_config.overvoltage);
    BIAS_ON();
    handle_BIAS_temp_correction();
    multicore_launch_core1(core1_entry);

    buzzer_set_freq(2700);
    set_buzzer(50000);
    vibrate(50000);

    while (true)
    {
        if (stdio_usb_connected() && !console_opened)
        {
            printf("Detector started!\n\r");
            printf("Console:\n\r");
            console_opened = 1;
        }
        if (console_opened)
        {
            handle_debug_rx();
            print_debug();
        }

        handle_BIAS_temp_correction();
        handle_bias_tolerance_check();
        serial_commands_handler();
        handle_vibrator();
        handle_buzzer();
    }
}
