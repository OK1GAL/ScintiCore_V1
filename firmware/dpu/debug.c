#include "header.h"

void handle_console_command();
uint8_t compare_command(const char *command);
void print_current_config();

// each bit enables different debug value
// 0: errors
// 1: Detector ID, SiPM type
// 2: Bias info
// 3: CPS
// 4: FW Build time

uint8_t debug_input_buf[DEBUG_INPUT_BUF_SIZE];

const char *detector_type_enum[] = {
    "Undefined",
    "Custom",
    "AFBR + LYSO",
    "AFBR + CsI",
    "MicroFC + CsI"};

int8_t c = 0;
int8_t dc = 0;
uint8_t counter = 0;

void handle_debug_rx()
{
    c = getchar_timeout_us(0);
    if (c != PICO_ERROR_TIMEOUT)
    {
        if (c == 8 && counter > 0) // check for backspace and if backspace is posible
        {
            // handle backspace
            counter--;
            printf("%c %c", 8, 8);
        }
        else if (c == 10 || c == 13) // check for linefeed
        {
            /* printf("\ncommand:\n");
            for (uint8_t i = 0; i < counter; i++)
            {
                printf("%c", console_input_buf[i]);
            }
            printf("\nsize: %d\n", counter); */
            printf("\n\r");
            handle_console_command();
            counter = 0;
            c = 0;
            for (int i = 0; i < DEBUG_INPUT_BUF_SIZE; i++)
            {
                debug_input_buf[i] = 0;
            }

            // printf("--");
            while (getchar_timeout_us(0) != PICO_ERROR_TIMEOUT)
            {
                /* code */
            }
            return;
        }
        else if (counter < DEBUG_INPUT_BUF_SIZE && c > 31 && c < 127) // check if buffer isn't full and handle input characters
        {
            printf("%c", c);
            debug_input_buf[counter] = c;
            counter++;
        }
        else if (c == 3) // check if buffer isn't full and handle input characters
        {
            if (current_meas_config.debug_print_en == 1)
            {
                current_meas_config.debug_print_en = 0;
                write_eeprom_single_uint8(MEAS_DESTINATION, MEAS_DEBUG_PRINT_STATE_ADDR, current_meas_config.debug_print_en);
                printf("Debug printout stoped.\n\r");
            }
        }
        else
        {
            // buffer is probably full or character is invalid, so do nothing
            busy_wait_us(1);
        }
        c = 0;
    }
}

void handle_console_command()
{
    if (compare_command("help"))
    {
        // set_console_color(CONSOLE_DCYAN_COLOR);
        printf("###SiPM detector help###\n\r");
        printf("help - prints help\n\r");
        printf("config - prints current config\n\r");
        printf("debugstart - continuously prints debug messages\n\r");
        printf("debugstop - stops printing debug messages\n\r");
        printf("printdbgmask - prints current debug mask\n\r");
        printf("setbuzzer x - sets buzzer to x\n\r");
        printf("setvibrator x - sets vibrator to x\n\r");
        printf("setleds x - sets LEDs to x\n\r");
        printf("setdbgmask [int] - sets the debug mask to x\n\r");
        printf("writeeeprom [destination] [address] [uint8 data] - writes single byte to eeprom\n\r");
        printf("setenoffset [int] - sets enetgy offset\n\r");
        printf("setenmult [float] - sets energy multiplier\n\r");
        printf("setintren [int] - sets intrinsic energy\n\r");
        printf("setovervoltage [int] - sets overvoltage in uV\n\r");
        printf("defaultsipmeeprom [ID] [TYPE] - set sipm eeprom to default values\n\r");
        printf("defaultmeaseeprom [ID] - set meas eeprom to default values\n\r");
        printf("printconf - prints current configs\n\r");
        printf("setinddiv - set indicator cps divider\n\r");
        printf("\n\r");
        printf("Debug mask bits:\n\r");
        printf("0(1): errors\n\r");
        printf("1(2): Detector ID, SiPM type\n\r");
        printf("2(4): Bias info\n\r");
        printf("3(8): CPS\n\r");
        printf("4(16): FW build time\n\r");
        printf("5(32): Doses\n\r");
        printf("6(64): Energy settings\n\r");

        // 0: errors
        // 1: Detector ID, SiPM type
        // 2: Bias info
        // 3: CPS
        // 4: FW Build time
        // set_console_color(CONSOLE_RESET_COLOR);
    }
    else if (compare_command("config"))
    {
        printf("Not yet implemented\n\r");
        // print_current_config();
    }
    else if (compare_command("debugstart"))
    {
        current_meas_config.debug_print_en = 1;
        write_eeprom_single_uint8(MEAS_DESTINATION, MEAS_DEBUG_PRINT_STATE_ADDR, current_meas_config.debug_print_en);
        printf("Debug printout started.\n\r");
        // print_current_config();
    }
    else if (compare_command("debugstop"))
    {
        current_meas_config.debug_print_en = 0;
        write_eeprom_single_uint8(MEAS_DESTINATION, MEAS_DEBUG_PRINT_STATE_ADDR, current_meas_config.debug_print_en);
        printf("Debug printout stoped.\n\r");
        // print_current_config();
    }
    else if (compare_command("printdbgmask"))
    {
        printf("Debug mask: %llu\n\r", current_meas_config.debug_mask);
        for (int i = 63; i >= 0; i--)
        {
            printf("%d", bit_check(current_meas_config.debug_mask, i));
        }
        printf("\n\r");
    }
    else if (compare_command("setdbgmask "))
    {
        current_meas_config.debug_mask = (uint64_t)atoll(&debug_input_buf[strlen("setdbgmask ")]);
        if (!write_eeprom_single_uint64(MEAS_DESTINATION, MEAS_DEBUG_MASK_ADDR, current_meas_config.debug_mask))
        {
            printf("EEPROM WRITE ERROR!\n\r");
        }

        printf("\n\r");
    }
    else if (compare_command("setbuzzer "))
    {
        buzzer_enable((uint8_t)atoi(&debug_input_buf[strlen("setbuzzer ")]));
        printf("\n\r");
    }
    else if (compare_command("setvibrator "))
    {
        vibrator_enable((uint8_t)atoi(&debug_input_buf[strlen("setvibrator ")]));
        printf("\n\r");
    }
    else if (compare_command("setleds "))
    {
        LEDs_enable((uint8_t)atoi(&debug_input_buf[strlen("setleds ")]));
        printf("\n\r");
    }
    else if (compare_command("writeeeprom "))
    {
        char *startpointer;
        startpointer = strtok(debug_input_buf, " ,.-");
        startpointer = strtok(NULL, " ,.-");
        uint8_t dest = (uint8_t)atoi(startpointer);
        startpointer = strtok(NULL, " ,.-");
        uint16_t addr = (uint16_t)atoi(startpointer);
        startpointer = strtok(NULL, " ,.-");
        uint8_t data = (uint8_t)atoi(startpointer);
        startpointer = strtok(NULL, " ,.-");

        printf("Writing to %d at address %d data %d\n\r", dest, addr, data);
        if (write_eeprom_single_uint8(dest, addr, data))
        {
            printf("EEPROM write successfull\n\r");
        }
        else
        {
            printf("EEPROM write failed\n\r");
        }

        printf("\n\r");
    }
    else if (compare_command("readeeprom "))
    {
        char *startpointer;
        startpointer = strtok(debug_input_buf, " ,.-");
        startpointer = strtok(NULL, " ,.-");
        uint8_t dest = (uint8_t)atoi(startpointer);
        startpointer = strtok(NULL, " ,.-");
        uint16_t addr = (uint16_t)atoi(startpointer);
        startpointer = strtok(NULL, " ,.-");

        printf("Reading dest %d at address %d\n\r", dest, addr);
        uint8_t ret = read_eeprom_single_uint8(dest, addr);
        if (ret != 0)
        {
            printf("EEPROM read successfull\n\r");
            printf("dest: %d addr: %d data: %d\n\r", dest, addr, ret);
        }
        else
        {
            printf("EEPROM read failed\n\r");
        }

        printf("\n\r");
    }
    else if (compare_command("setenoffset "))
    {
        char *startpointer;
        startpointer = strtok(debug_input_buf, " ,-");
        startpointer = strtok(NULL, " ,-");
        uint16_t offset_to_set = (uint16_t)atoi(startpointer);

        printf("Setting offset to: %d\n\r", offset_to_set);
        set_energy_offset(offset_to_set);

        printf("\n\r");
    }
    else if (compare_command("setenmult "))
    {
        char *startpointer;
        startpointer = strtok(debug_input_buf, " ,-");
        startpointer = strtok(NULL, " ,-");
        float energy_mult_to_set = (float)atof(startpointer);
        printf("Setting multiplier to: %f\n\r", energy_mult_to_set);
        set_energy_multiplier(energy_mult_to_set);

        printf("\n\r");
    }
    else if (compare_command("setintren "))
    {
        char *startpointer;
        startpointer = strtok(debug_input_buf, " ,-");
        startpointer = strtok(NULL, " ,-");
        uint32_t intr_energy_to_set = (uint32_t)atol(startpointer);

        printf("Setting intrinsic energy to: %lu\n\r", intr_energy_to_set);
        set_intrinsic_energy(intr_energy_to_set);
        printf("\n\r");
    }
    else if (compare_command("setngyscoeff "))
    {
        char *startpointer;
        startpointer = strtok(debug_input_buf, " ,");
        startpointer = strtok(NULL, " ,");
        double ngys_coeff_to_set = atof(startpointer);

        printf("Setting nGy/s coeff to: %e\n\r", ngys_coeff_to_set);
        set_ngys_coeff(ngys_coeff_to_set);
        printf("\n\r");
    }
    else if (compare_command("setusvhcoeff "))
    {
        char *startpointer;
        startpointer = strtok(debug_input_buf, " ,");
        startpointer = strtok(NULL, " ,");
        double usvh_coeff_to_set = atof(startpointer);

        printf("Setting uSv/h coeff to: %e\n\r", usvh_coeff_to_set);
        set_usvh_coeff(usvh_coeff_to_set);
        printf("\n\r");
    }
    else if (compare_command("setovervoltage "))
    {
        char *startpointer;
        startpointer = strtok(debug_input_buf, " ,-");
        startpointer = strtok(NULL, " ,-");
        uint32_t ovv_energy_to_set = (uint32_t)atol(startpointer);

        printf("Setting intrinsic energy to: %lu\n\r", ovv_energy_to_set);
        set_overvoltage(ovv_energy_to_set);
        printf("\n\r");
    }
    else if (compare_command("defaultsipmeeprom"))
    {
        char *startpointer;
        startpointer = strtok(debug_input_buf, " ,.-");
        startpointer = strtok(NULL, " ,.-");
        uint8_t sipm_id = (uint16_t)atoi(startpointer);
        startpointer = strtok(NULL, " ,.-");
        uint16_t sipm_type = (uint16_t)atoi(startpointer);
        startpointer = strtok(NULL, " ,.-");

        printf("Setting default sipm eeprom with ID: %d and type %d\n\r", sipm_id, sipm_type);
        sipm_eeprom_write_default(sipm_id, sipm_type);
        printf("Restarting...\n\r");
        watchdog_reboot(0, 0, 0);
    }
    else if (compare_command("defaultmeaseeprom"))
    {
        char *startpointer;
        startpointer = strtok(debug_input_buf, " ,.-");
        startpointer = strtok(NULL, " ,.-");
        uint8_t meas_id = (uint16_t)atoi(startpointer);
        startpointer = strtok(NULL, " ,.-");

        printf("Setting default meas eeprom with ID: %d\n\r", meas_id);
        meas_eeprom_write_default(meas_id);
        printf("Restarting...\n\r");
        watchdog_reboot(0, 0, 0);
    }
    else if (compare_command("setinddiv "))
    {
        char *startpointer;
        startpointer = strtok(debug_input_buf, " ,-");
        startpointer = strtok(NULL, " ,-");
        uint16_t divider_to_set = (uint16_t)atoi(startpointer);

        printf("Setting divider to: %d\n\r", divider_to_set);
        set_indicator_cps_divider(divider_to_set);

        printf("\n\r");
    }
    else if (compare_command("printconf"))
    {
        print_current_config();
        printf("\n\r");
    }
    else
    {
        // set_console_color(CONSOLE_DRED_COLOR);
        printf("Command unknown, type \"help\" for help\n");
        // set_console_color(CONSOLE_RESET_COLOR);
    }
}

// if command doesn't match it returns 0, otherwise it returns number of valid characters
uint8_t compare_command(const char *command)
{
    uint8_t ret = 0;
    for (uint8_t i = 0; i < strlen(command); i++)
    {
        if (debug_input_buf[i] != command[i])
        {
            return 0;
        }
        else
        {
            ret++;
        }
    }
    return ret;
}

void set_console_color(uint8_t color)
{
    switch (color)
    {
    case CONSOLE_RESET_COLOR:
        printf("\033[0m");
        break;
    case CONSOLE_DGRAY_COLOR:
        printf("\033[1;30m");
        break;
    case CONSOLE_DRED_COLOR:
        printf("\033[1;31m");
        break;
    case CONSOLE_DGREEN_COLOR:
        printf("\033[1;32m");
        break;
    case CONSOLE_YELLOW_COLOR:
        printf("\033[1;33m");
        break;
    case CONSOLE_DBLUE_COLOR:
        printf("\033[1;34m");
        break;
    case CONSOLE_DMAGENTA_COLOR:
        printf("\033[1;35m");
        break;
    case CONSOLE_DCYAN_COLOR:
        printf("\033[1;36m");
        break;
    case CONSOLE_WHITE_COLOR:
        printf("\033[1;37m");
        break;

    default:
        printf("\033[0m");
        break;
    }
}

uint64_t last_debug_print_time = 0;
void print_debug()
{
    if (current_meas_config.debug_print_en == 1)
    {
        if (time_us_64() > last_debug_print_time + 1000000)
        {
            gpio_put(STATUS_LED, !gpio_get(STATUS_LED));

            if (bit_check(current_meas_config.debug_mask, 0))
            {
                printf("DBG00: Errors: %d      \n", internal_errors);
            }
            if (bit_check(current_meas_config.debug_mask, 1))
            {
                printf("DBG01: SiPM carier ID: %d SiPM type: %d     \n", current_sipm_config.carier_id, current_sipm_config.detector_type);
            }
            if (bit_check(current_meas_config.debug_mask, 2))
            {
                printf("DBG02: Current set BIAS(uV): %lu  Current bias correction interval(us): %lu      \n", current_sipm_config.typical_breakdown + current_sipm_config.overvoltage, current_sipm_config.bias_corr_interval);
                printf("DBG02: Current set BIAS to DAC(uV): %lu  Current temp(°C): %f      \n", current_bias_voltage, last_temp);
                printf("DBG02: Current set BIAS from ADC(uV): %lu      \n", read_bias_adc_uv());
            }
            if (bit_check(current_meas_config.debug_mask, 3))
            {
                printf("DBG03: Counts per second: %d      PIO cps: %lu\n", counts_per_second, hw_counted_cps);
            }
            if (bit_check(current_meas_config.debug_mask, 4))
            {
                printf("DBG04: Build: %s %s     \n", __DATE__, __TIME__);
            }
            if (bit_check(current_meas_config.debug_mask, 5))
            {
                printf("DBG05: keV/s: %f\tnGy/s: %f\tequivalent uSv/h: %f\teffective uSv/h: %f\ttissue weighting factor: %f\n", energy_per_second_kev, absorbed_energy_per_second_nGy, equivalent_dose_per_hour_uSv_h, effective_dose_rate_uSv_h, tissue_weighting_factor);
            }
            if (bit_check(current_meas_config.debug_mask, 6))
            {
                printf("DBG06: intrinsic keV/s: %lu\ten mult: %f\ten offset %d\n", current_sipm_config.intrinsic_kevs, current_sipm_config.energy_mult, current_sipm_config.energy_offset);
            }

            last_debug_print_time = time_us_64();
        }
    }
}

void print_current_config()
{
    printf("SiPM config:\n\r");
    printf("Carier ID: %d\n\r", current_sipm_config.carier_id);
    printf("SiPM type: %d (%s)\n\r", current_sipm_config.detector_type, detector_type_enum[current_sipm_config.detector_type]);
    printf("Breakdown: %luuV\n\r", current_sipm_config.typical_breakdown);
    printf("Max bias: %luuV\n\r", current_sipm_config.max_bias);
    printf("Temperature coefficient: %luuV\n\r", current_sipm_config.tempco);
    printf("Overvoltage: %lu\n\r", current_sipm_config.overvoltage);
    printf("Default bias temperature: %lu\n\r", current_sipm_config.default_bias_temp);
    printf("Bias correction interval: %luus\n\r", current_sipm_config.bias_corr_interval);
    printf("Energy offset: %d\n\r", current_sipm_config.energy_offset);
    printf("Energy multiplier: %f\n\r", current_sipm_config.energy_mult);
    printf("Intrinsic energy: %lukeV\n\r", current_sipm_config.intrinsic_kevs);
    printf("nGy/s coefficient: %e\n\r", current_sipm_config.nGys_coeff);
    printf("uSv/h coefficient: %e\n\r", current_sipm_config.uSvh_coeff);
    printf("\n\rMeas config:\n\r");
    printf("Board ID: %d\n\r", current_meas_config.board_id);
    printf("Buzzer enable: %d\n\r", current_meas_config.buzzer_en);
    printf("Vibrator enable: %d\n\r", current_meas_config.vibrator_en);
    printf("Debug mask: %llu\n\r", current_meas_config.debug_mask);
    printf("Debug print: %d\n\r", current_meas_config.debug_print_en);
    printf("LEDs enable: %d\n\r", current_meas_config.LEDs_en);
}