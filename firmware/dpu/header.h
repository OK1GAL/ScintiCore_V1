#ifndef __HEADER__
#define __HEADER__

#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/i2c.h"
#include "hardware/uart.h"
#include "hardware/gpio.h"
#include "hardware/adc.h"
#include "hardware/pwm.h"
#include "hardware/pio.h"
#include "hardware/watchdog.h"
#include <string.h>
#include <stdlib.h>
#include "pico/multicore.h"
#include "pulse_counter.pio.h"

#define __DEBUG_ENABLE__

#define DEBUG_INPUT_BUF_SIZE 32

#define CONSOLE_RESET_COLOR 0
#define CONSOLE_DGRAY_COLOR 1
#define CONSOLE_DRED_COLOR 2
#define CONSOLE_DGREEN_COLOR 3
#define CONSOLE_YELLOW_COLOR 4
#define CONSOLE_DBLUE_COLOR 5
#define CONSOLE_DMAGENTA_COLOR 6
#define CONSOLE_DCYAN_COLOR 7
#define CONSOLE_WHITE_COLOR 8

extern uint8_t debugprint;
extern uint64_t current_debug_mask;
void print_debug();
void handle_debug_rx();
void set_console_color(uint8_t color);
extern uint32_t internal_errors;
uint64_t bit_set(uint64_t number, uint64_t n);
uint64_t bit_clear(uint64_t number, uint64_t n);
uint64_t bit_set_to(uint64_t number, uint64_t n, uint64_t x);
uint8_t bit_check(uint64_t number, uint64_t n);


extern uint16_t MEAS_board_ID;

typedef struct {
    uint16_t carier_id;
    uint8_t detector_type;
    uint32_t typical_breakdown;
    uint32_t max_bias;
    uint32_t tempco;
    uint32_t overvoltage;
    uint32_t default_bias_temp;
    uint32_t bias_corr_interval;
    uint16_t energy_offset;
    float energy_mult;
    uint32_t intrinsic_kevs;
    double nGys_coeff;
    double uSvh_coeff;
}sipm_config;

typedef struct {
    uint16_t board_id;
    uint8_t buzzer_en;
    uint8_t vibrator_en;
    uint64_t debug_mask;
    uint8_t debug_print_en;
    uint8_t LEDs_en;
    uint16_t indicator_cps_divder;
    uint8_t click_enable;
}meas_config;


extern sipm_config current_sipm_config;
extern meas_config current_meas_config;

//----------------------HW----------------------//

//IO defs

#define UART_PORT uart0
#define UART_TX 0
#define UART_RX 1

#define GPIO2 2 //used as DIR
#define RS485_DIR_PIN GPIO2
#define GPIO3 3 

#define I2C_PORT i2c0
#define I2C_SDA 4
#define I2C_SCL 5

#define MUX_A0 6
#define MUX_A1 7
#define MUX_A2 8

#define GPLED0 9 //LED1 on PCB
#define GPLED1 10 //LED2 on PCD
#define GPLED2 11 //LED3 on PCB
#define GPLED3 12 //LED4 on PCB

#define PULSE_IND_LED GPLED0
#define UART_ACT_LED GPLED1

#define BUZZER 13
#define VIBRATOR 14
#define PULSE_LED 15

#define INT 18
#define DETECTOR_RESET 19
#define BIAS_NSHDN 20
#define BIAS_DATA 21
#define BIAS_CLK 22
#define BIAS_SYNC 23 // 23 in final version //17 for test
#define SIPM_LED 24 // can't be used on oficial rpi pico board
#define STATUS_LED 25

#define PEAK_ADC_PIN 26
#define PEAK_ADC_CHANNEL 0
#define RAW_SIGNAL_ADC_PIN 27
#define RAW_SIGNAL_ADC_CHANNEL 1
#define MUX_ADC_PIN 28
#define MUX_ADC_CHANNEL 2

#define MUX_SiPM_V_INPUT 7
#define MUX_INT_V_INPUT 6
#define MUX_3VREF_INPUT 4

//I2C addresses
#define TEMP_ADDR 0x48
#define SIPM_MEM_ADDR 0x52 // and 0x5A
#define MEAS_MEM_ADDR 0x50

//constants
#define ADC_uV_PER_BIT 806
#define bias_resistor_divider_ratio 13.2093
#define PWM_CLK 31250 //for use in PWM

//variables
extern uint buzzer_slice_num;

//functions
void initHW();
void irq_callback(uint gpio, uint32_t events);
void disable_all_interrupts();
void enable_all_interrupts();
//ADC functions
void set_ADC_input(uint8_t input);
uint32_t read_bias_adc_uv();
uint16_t read_INT_level();
//peripheral functions
void vibrate(uint64_t duration_us);
void handle_vibrator();

void buzzer_PWM_init();
void buzzer_PWM_enable(uint8_t enable);
void buzzer_set_freq(float frequency);

void set_buzzer(uint64_t duration_us);
void handle_buzzer();

void buzzer_enable(uint8_t en);
void vibrator_enable(uint8_t en);
void clicks_enable(uint8_t en);

void pulse_led(uint64_t duration_us);
void handle_pulse_led();

void LEDs_enable(uint8_t en);
//--------------------TMP102--------------------//

//register defs
#define TEMPERATURE_REGISTER 0x00
#define CONFIG_REGISTER 0x01
#define T_LOW_REGISTER 0x02
#define T_HIGH_REGISTER 0x03

extern float last_temp;
//functions
void TMP102_openPointerRegister(uint8_t pointerReg);
uint8_t TMP102_readRegister(bool registerNumber);
void TMP102_setConversionRate(uint8_t rate);
void TMP102_setExtendedMode(bool mode);
float TMP102_readTempC(void);

//--------------------DAC8411-------------------//

//DAC modes
//use DAC_NORMAL_MODE for normal operation, others are standby
#define DAC_NORMAL_MODE 0b00
#define DAC_1K_PD_MODE 0b01
#define DAC_100K_PD_MODE 0b10
#define DAC_HI_Z_PD_MODE 0b11

//constants
#define dac_uV_per_bit 45
#define bias_uV_per_bit 1680
#define dac_uV_limit 2000000


//functions
uint32_t writeDACreg(uint32_t value, uint32_t mode);
void setDACvoltageuV(uint32_t voltageuv);
void setBIASvoltageuV(uint32_t voltageuv);

//--------------------SiPM----------------------//

//--------------------BIAS----------------------//
//constants
#define max_bias_voltage_uV  45000000
#define bias_correction_interval_us  10000000
#define max_adc_bias_deviation_from_setpoint_uV 1000000
//variables
extern int32_t current_bias_voltage;

//functions
void BIAS_ON();
void BIAS_OFF(); //PSU outputs cca 3V when turned off
void handle_BIAS_temp_correction();
void handle_bias_tolerance_check();

uint8_t set_overvoltage(uint32_t _ovv);
uint8_t set_breakdown_voltage(uint32_t _brv);

//--------------------Detector------------------//
//constants
#define pulse_led_on_time_us 3000
#define pulse_buzzer_on_time_us 5000
#define pulse_vibrate_on_time_us 50000
extern uint16_t counts_per_pulse_indicator;

#define DEFAULT_WEIGHTING_FACTOR 0.2857 // something in the middle
#define DEFAULT_SATURATION_CPS 30000
#define DEFAULT_SATURATION_HYSTERESIS_CPS 2000
//variables
extern uint16_t counts_per_second;
extern uint32_t histogram[4096];

extern uint32_t hw_counted_cps;

extern float histogram_kev[4096];

extern float tissue_weighting_factor;

extern double energy_per_second_kev;
extern double absorbed_energy_per_second_nGy;
extern double equivalent_dose_per_hour_uSv_h;
extern double effective_dose_rate_uSv_h;

//functions
void detector_irq_handler();
void handle_detector();
void init_detector_kev();
void init_hw_pulse_counter(void);
uint8_t set_energy_multiplier(float _mult);
uint8_t set_energy_offset(uint16_t _off);
uint8_t set_intrinsic_energy(uint32_t _intr);
uint8_t set_ngys_coeff(double _coeff);
uint8_t set_usvh_coeff(double _coeff);
uint8_t set_indicator_cps_divider(uint16_t divider);

void set_gamma_counting_irq(bool enable);
bool get_current_gc_irq_state();
void put_new_kev_per_second(double kps);
double get_kev_per_secong_avg();

//--------------------Serial--------------------//
//constants
#define BAUD_RATE 115200
#define DATA_BITS 8
#define STOP_BITS 1
#define PARITY    UART_PARITY_NONE

//variables
extern int UART_IRQ;

//functions
void uart_rx_irq_handler();
void serial_commands_handler();
uint8_t send_payload(uint16_t _size);

//--------------------EEPROM--------------------//
#define MEAS_DESTINATION 0
#define SIPM_DESTINATION 1
uint8_t write_eeprom_single_uint8(uint16_t destination, uint16_t address, uint8_t data);
uint8_t write_eeprom_single_uint16(uint16_t destination, uint16_t address, uint16_t data);
uint8_t write_eeprom_single_uint32(uint16_t destination, uint16_t address, uint32_t data);
uint8_t write_eeprom_single_uint64(uint16_t destinantion, uint16_t start_address, uint64_t data);
uint8_t read_eeprom_single_uint8(uint16_t destination, uint16_t address);
uint16_t read_eeprom_single_uint16(uint16_t destination, uint16_t start_address);
uint32_t read_eeprom_single_uint32(uint16_t destination, uint16_t start_address);

uint8_t write_eeprom_double(uint16_t destination, uint16_t start_address, double data);
double read_eeprom_double(uint16_t destination, uint16_t start_address);

void load_config_from_eeprom();
uint8_t sipm_eeprom_write_default(uint16_t _sipm_carier_ID, uint8_t _sipm_type);
uint8_t meas_eeprom_write_default(uint16_t _meas_ID);

uint8_t sipm_write_full_config(sipm_config _config);
uint8_t sipm_read_full_config(sipm_config *_config);
uint8_t meas_write_full_config(meas_config _config);
uint8_t meas_read_full_config(meas_config *_config);

//--------------------MCU EEPROM----------------//
#define MEAS_ID_ADDR 0x0000//uint16
#define MEAS_BUZZER_EN_ADDR 0x0002//uint8
#define MEAS_VIBRATOR_EN_ADDR 0x0003//uint8
#define MEAS_DEBUG_MASK_ADDR 0x0004//uint64
#define MEAS_DEBUG_PRINT_STATE_ADDR 0x000C//uint8
#define MEAS_LEDS_STATE_ADDR 0x000D//uint8
#define MEAS_INDICATOR_DIVIDER_ADDR 0x000E

//--------------------SiPM EEPROM---------------//
//define start addr
#define SIPM_ID_ADDR 0x0000 //uint16
#define SIPM_TYPE_ADDR 0x0002 //uint16
#define SIPM_TYP_BREAKDOWN_ADDR 0x0003 //uint32
#define SIPM_MAX_BIAS_ADDR 0x0007 //uint32
#define SIPM_TEMPCO_ADDR 0x000B //uint32
#define SIPM_OVERVOLTAGE_ADDR 0x000F //uint32
#define SIPM_DEFAULT_BIAS_TEMP_ADDR 0x0013 //uint32
#define SIPM_BIAS_CORRECTION_INTERVAL_ADDR 0x00017 //uint32
#define SIPM_ENERGY_OFFSET_ADDR 0x001B //uint16
#define SIPM_ENERGY_MULT_ADDR 0x001D //uint32
#define SIPM_INTRINSIC_ENERGY_ADDR 0x0021 //uint32
#define SIPM_NGYS_COEFF_ADDR 0x0025 //double (uint64)
#define SIPM_USVH_COEFF_ADDR 0x002D //double (uint64)



#endif