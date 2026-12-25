#include "header.h"

bool detector_saturated = 0;
uint16_t counts_per_second = 0;
uint16_t counts_per_second_intermediate = 0;

double energy_per_second_kev = 0;
double energy_per_second_kev_intermediate = 0;
double absorbed_energy_per_second_nGy = 0; // Also called kerma (kinetic energy release in mass) J/kg = Gy
double equivalent_dose_per_hour_uSv_h = 0;
double effective_dose_rate_uSv_h = 0;

uint16_t max_sample_value = 0;
uint16_t min_sample_value = 0xffff;

uint64_t pulse_led_trigger_time = 0;

uint32_t histogram[4096];

float histogram_kev[4096];

uint16_t current_sample = 0;

uint16_t indicator_counter = 0;

float tissue_weighting_factor = DEFAULT_WEIGHTING_FACTOR;

#define KPS_ARR_SIZE 10
double last_kev_per_count_arr[KPS_ARR_SIZE];

// E(keV) = offset+k*sample

static PIO hw_pio = pio0;
static uint hw_sm = 0;
static uint32_t last_raw_count = 0xFFFFFFFF;

uint32_t hw_counted_cps = 0; // cps counted by the pio

/**
 * @brief Initializes PIO edge counting on pin 18.
 * Call this alongside your normal GPIO IRQ setup.
 */
void init_hw_pulse_counter(void)
{
    // Add program to PIO memory and start state machine
    uint offset = pio_add_program(hw_pio, &pulse_counter_program);
    pulse_counter_program_init(hw_pio, hw_sm, offset, INT);
}

/**
 * @brief Reads the total number of hardware pulses counted since the last call.
 * Uses atomic PIO instruction injection without stalling or resetting the SM.
 * @return Total pulses elapsed during the gate window
 */
uint32_t sample_hw_pulse_counter(void)
{
    // 1. Copy X to ISR without stopping execution
    pio_sm_exec(hw_pio, hw_sm, pio_encode_mov(pio_isr, pio_x));

    // 2. Push ISR to RX FIFO (non-blocking, threshold 0)
    pio_sm_exec(hw_pio, hw_sm, pio_encode_push(false, false));

    // 3. Read raw decrementing count from FIFO
    uint32_t current_raw_count = pio_sm_get_blocking(hw_pio, hw_sm);

    // 4. Calculate elapsed pulses (last - current because X counts down)
    uint32_t elapsed_pulses = last_raw_count - current_raw_count;
    last_raw_count = current_raw_count;

    return elapsed_pulses;
}

void detector_init()
{
    for (int i = 0; i < 4096; i++)
    {
        histogram[i] = 0;
    }
    init_detector_kev();
}
void detector_irq_handler()
{
    // disable_all_interrupts();
    adc_select_input(PEAK_ADC_CHANNEL);
    current_sample = adc_read();
    if (current_sample != 511 && current_sample != 1535 && current_sample != 2559 && current_sample != 3583)
    {
        gpio_put(DETECTOR_RESET, 1);
        busy_wait_us(10);
        gpio_put(DETECTOR_RESET, 0);
        histogram[current_sample]++;
        if (current_sample < min_sample_value)
        {
            min_sample_value = current_sample;
            // printf("Min sample: %d  Max sample: %d\n", min_sample_value, max_sample_value);
        }

        if (current_sample > max_sample_value)
        {
            max_sample_value = current_sample;
            // printf("Min sample: %d  Max sample: %d\n", min_sample_value, max_sample_value);
        }

        indicator_counter++;
        if (indicator_counter >= current_meas_config.indicator_cps_divder)
        {
            set_buzzer(pulse_buzzer_on_time_us);
            vibrate(pulse_vibrate_on_time_us);
            pulse_led(10000);
            pulse_led_trigger_time = time_us_64();
            indicator_counter = 0;
        }

        counts_per_second_intermediate++;
        energy_per_second_kev_intermediate = energy_per_second_kev_intermediate + histogram_kev[current_sample];

        // printf("Raw sample: %d\n",current_sample);
        // enable_all_interrupts();
    }
}

uint64_t last_CPS_measure_time = 0;

void handle_detector()
{
    if ((time_us_64() > pulse_led_trigger_time + pulse_led_on_time_us) && gpio_get(PULSE_IND_LED))
    {
        gpio_put(PULSE_IND_LED, 0);
    }
    if (time_us_64() > last_CPS_measure_time + 1000000)
    {
        last_CPS_measure_time = time_us_64();
        hw_counted_cps = sample_hw_pulse_counter();

        /*
        if (hw_counted_cps > DEFAULT_SATURATION_CPS + DEFAULT_SATURATION_HYSTERESIS_CPS)
        {
            // check if it was previously saturated
            // save kev/count to new variable so it doesnt need to be calculated each second
            detector_saturated = 1;
            if (get_current_gc_irq_state())
            {
                set_gamma_counting_irq(0);
            }
        }
        else if (hw_counted_cps < DEFAULT_SATURATION_CPS - DEFAULT_SATURATION_HYSTERESIS_CPS)
        {
            detector_saturated = 0;
            if (!get_current_gc_irq_state())
            {
                set_gamma_counting_irq(1);
            }
        }
        */

        // if (detector_saturated)
        if (0)
        {
        }
        else
        {

            counts_per_second = counts_per_second_intermediate;
            counts_per_second_intermediate = 0;
            energy_per_second_kev = energy_per_second_kev_intermediate;
            energy_per_second_kev_intermediate = 0;
            put_new_kev_per_second(energy_per_second_kev / (double)counts_per_second);
        }

        if (energy_per_second_kev >= current_sipm_config.intrinsic_kevs)
        {
            energy_per_second_kev = energy_per_second_kev - current_sipm_config.intrinsic_kevs;
        }
        else
        {
            energy_per_second_kev = 0;
        }

        put_new_kev_per_second(energy_per_second_kev / (double)counts_per_second);

        // absorbed_energy_per_second_nGy = (double)energy_per_second_kev * (double)(6.36E-5); // for lyso
        // equivalent_dose_per_hour_uSv_h = (double)energy_per_second_kev * (double)(2.29E-4); // for lyso
        absorbed_energy_per_second_nGy = (double)energy_per_second_kev * current_sipm_config.nGys_coeff; // for CsI
        equivalent_dose_per_hour_uSv_h = (double)energy_per_second_kev * current_sipm_config.uSvh_coeff; // for CsI
        effective_dose_rate_uSv_h = equivalent_dose_per_hour_uSv_h * tissue_weighting_factor;
    }
}

void init_detector_kev()
{
    for (int i = 0; i < 4096; i++)
    {
        histogram_kev[i] = (float)current_sipm_config.energy_offset + ((float)current_sipm_config.energy_mult * (float)i);
    }
}

uint8_t set_energy_multiplier(float _mult)
{
    current_sipm_config.energy_mult = _mult;
    uint32_t energy_mult_eeprom = (uint32_t)(_mult * 1000.f);
    if (write_eeprom_single_uint32(SIPM_DESTINATION, SIPM_ENERGY_MULT_ADDR, energy_mult_eeprom))
    {
        printf("Energy multiplier set to %lu\n", energy_mult_eeprom);
        init_detector_kev();
        return 1;
    }
    else
    {
        printf("Seting multiplier to %lu failed!\n", energy_mult_eeprom);
        return 0;
    }

    return 0;
}

uint8_t set_energy_offset(uint16_t _off)
{
    current_sipm_config.energy_offset = _off;
    if (write_eeprom_single_uint16(SIPM_DESTINATION, SIPM_ENERGY_OFFSET_ADDR, current_sipm_config.energy_offset))
    {
        printf("Energy offset set to %d\n", current_sipm_config.energy_offset);
        init_detector_kev();
        return 1;
    }
    else
    {
        printf("Seting offset to %d failed!\n", current_sipm_config.energy_offset);
        return 0;
    }

    return 0;
}

uint8_t set_intrinsic_energy(uint32_t _intr)
{
    current_sipm_config.intrinsic_kevs = _intr;
    if (write_eeprom_single_uint32(SIPM_DESTINATION, SIPM_INTRINSIC_ENERGY_ADDR, current_sipm_config.intrinsic_kevs))
    {
        printf("Intrinsic energy set to %lu\n", current_sipm_config.intrinsic_kevs);
        return 1;
    }
    else
    {
        printf("Intrinsic energy to %lu failed!\n", current_sipm_config.intrinsic_kevs);
        return 0;
    }

    return 0;
}

uint8_t set_ngys_coeff(double _coeff)
{
    current_sipm_config.nGys_coeff = _coeff;
    if (write_eeprom_double(SIPM_DESTINATION, SIPM_NGYS_COEFF_ADDR, current_sipm_config.nGys_coeff))
    {
        printf("nGy/s coefficient set to %f\n", current_sipm_config.nGys_coeff);
        return 1;
    }
    else
    {
        printf("nGy/s coefficient to %f failed!\n", current_sipm_config.nGys_coeff);
        return 0;
    }

    return 0;
}

uint8_t set_usvh_coeff(double _coeff)
{
    current_sipm_config.uSvh_coeff = _coeff;
    if (write_eeprom_double(SIPM_DESTINATION, SIPM_USVH_COEFF_ADDR, current_sipm_config.uSvh_coeff))
    {
        printf("uSv/h coefficient set to %f\n", current_sipm_config.uSvh_coeff);
        return 1;
    }
    else
    {
        printf("uSv/h coefficient to %f failed!\n", current_sipm_config.uSvh_coeff);
        return 0;
    }

    return 0;
}

uint8_t set_indicator_cps_divider(uint16_t divider)
{
    current_meas_config.indicator_cps_divder = divider;
    if (write_eeprom_single_uint16(MEAS_DESTINATION, MEAS_INDICATOR_DIVIDER_ADDR, current_meas_config.indicator_cps_divder))
    {
        printf("Indicator divider set to %d\n", current_meas_config.indicator_cps_divder);
        return 1;
    }
    else
    {
        printf("Setting indicator divider to %d failed!\n", current_meas_config.indicator_cps_divder);
        return 0;
    }

    return 0;
}

bool current_gc_irq_state = 1;
void set_gamma_counting_irq(bool enable)
{
    gpio_set_irq_enabled(INT, GPIO_IRQ_EDGE_RISE, enable);
    current_gc_irq_state = enable;
}

bool get_current_gc_irq_state()
{
    return current_gc_irq_state;
}

uint8_t last_kps_index = 0;
void put_new_kev_per_second(double kps)
{
    last_kev_per_count_arr[last_kps_index] = kps;
    last_kps_index++;
    if (last_kps_index >= KPS_ARR_SIZE)
    {
        last_kps_index = 0;
    }
}

double get_kev_per_secong_avg()
{
    double kps_sum = 0;
    for (uint8_t i = 0; i < KPS_ARR_SIZE; i++)
    {
        kps_sum = +last_kev_per_count_arr[i];
    }
    return kps_sum / KPS_ARR_SIZE;
}