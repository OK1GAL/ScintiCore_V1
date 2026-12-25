#include "header.h"

#define DOUBLE_CLICK_TIMEOUT  150  // Max time (ms) between clicks for a double-click
#define LONG_PRESS_TIME       1000 // Time (ms) for a standard control long press
#define SHUTDOWN_PRESS_TIME   10000// Time (ms) for system shutdown

// Helper function to get current time in milliseconds since boot up
static uint32_t get_tick_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

void Button_Init(Button_t *btn) {
    if (btn->debounceDelay == 0) btn->debounceDelay = 50; 
    
    btn->lastState = BUTTON_RELEASED;
    btn->lastDebounceTime = 0;
    btn->pressStartTime = 0;
    btn->lastReleaseTime = 0;
    btn->clickCount = 0;
    btn->longPressFired = false;
    btn->shutdownFired = false;

    // Set up standard ESP-IDF GPIO configuration
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << btn->pin),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = btn->inverted ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
        .pull_down_en = btn->inverted ? GPIO_PULLDOWN_DISABLE : GPIO_PULLDOWN_ENABLE,
        .intr_type = GPIO_INTR_DISABLE // Polling mode matching your original logic
    };
    gpio_config(&io_conf);
}

ButtonEvent_t Button_Process(Button_t *btn) {
    // Read pin level using ESP-IDF API
    bool rawReading = (gpio_get_level(btn->pin) == 1);
    if (btn->inverted) rawReading = !rawReading;

    ButtonState_t currentState = rawReading ? BUTTON_PRESSED : BUTTON_RELEASED;
    uint32_t now = get_tick_ms();
    ButtonEvent_t generatedEvent = BUTTON_EVENT_NONE;

    // 1. Handle Debouncing
    if (currentState != btn->lastState) {
        if ((now - btn->lastDebounceTime) > btn->debounceDelay) {
            
            // --- State Transition: RELEASED -> PRESSED ---
            if (currentState == BUTTON_PRESSED && btn->lastState == BUTTON_RELEASED) {
                btn->pressStartTime = now;
                btn->longPressFired = false;
                btn->shutdownFired = false;
            }
            
            // --- State Transition: PRESSED -> RELEASED ---
            else if (currentState == BUTTON_RELEASED && btn->lastState == BUTTON_PRESSED) {
                // Only register a click if we didn't already trigger a long press/shutdown
                if (!btn->longPressFired && !btn->shutdownFired) {
                    btn->clickCount++;
                    btn->lastReleaseTime = now;
                }
            }
            
            btn->lastState = currentState;
            btn->lastDebounceTime = now;
        }
    }

    // 2. Handle WHILE HELD Down (Long Press & Shutdown)
    if (btn->lastState == BUTTON_PRESSED) {
        uint32_t pressDuration = now - btn->pressStartTime;

        // Check 10s Shutdown first
        if (pressDuration >= SHUTDOWN_PRESS_TIME && !btn->shutdownFired) {
            btn->shutdownFired = true;
            generatedEvent = BUTTON_EVENT_SHUTDOWN_PRESS;
        }
        // Check 1s Control Press
        else if (pressDuration >= LONG_PRESS_TIME && !btn->longPressFired && !btn->shutdownFired) {
            btn->longPressFired = true;
            generatedEvent = BUTTON_EVENT_LONG_PRESS;
        }
    }

    // 3. Handle WHILE RELEASED (Evaluating Single vs Double Click)
    if (btn->lastState == BUTTON_RELEASED && btn->clickCount > 0) {
        // Wait to see if the user is going to click again
        if ((now - btn->lastReleaseTime) > DOUBLE_CLICK_TIMEOUT) {
            if (btn->clickCount >= 2) {
                generatedEvent = BUTTON_EVENT_DOUBLE_CLICK;
            } else {
                generatedEvent = BUTTON_EVENT_SINGLE_CLICK;
            }
            btn->clickCount = 0; // Reset counter
        }
    }

    return generatedEvent;
}