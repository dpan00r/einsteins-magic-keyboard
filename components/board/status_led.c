#include "status_led.h"

#include <stdbool.h>

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define LED_GPIO GPIO_NUM_2
#define TICK_MS 50

typedef enum { OFF, SOLID, FLICKER, FAST, SLOW, FLASH_1, FLASH_2, FLASH_3 } pattern_t;

static volatile link_state_t s_keyboard = LINK_UNUSED;
static volatile link_state_t s_computer = LINK_UNUSED;
static volatile hold_t s_hold = HOLD_NONE;

static pattern_t choose(link_state_t keyboard, link_state_t computer, hold_t hold)
{
    if (hold != HOLD_NONE) {
        return hold == HOLD_COMPUTER ? FLICKER : OFF;
    }
    if (keyboard == LINK_ERROR || computer == LINK_ERROR) {
        return FLASH_3;
    }
    if (keyboard == LINK_PAIRING || computer == LINK_PAIRING) {
        return FAST;
    }
    if (keyboard == LINK_UNUSED) {
        keyboard = computer;
    } else if (computer == LINK_UNUSED) {
        computer = keyboard;
    }
    if (keyboard == computer) {
        return keyboard == LINK_CONNECTED ? SOLID : SLOW;
    }
    return keyboard == LINK_MISSING ? FLASH_1 : FLASH_2;
}

// Flashes of 100 ms, 300 ms apart, repeated every 2 seconds.
static bool flashes(unsigned count, unsigned ms)
{
    ms %= 2000;
    return ms / 300 < count && ms % 300 < 100;
}

static bool level(pattern_t pattern, unsigned ms)
{
    switch (pattern) {
    case OFF:     return false;
    case SOLID:   return true;
    case FLICKER: return ms % 100 < 50;
    case FAST:    return ms % 200 < 100;
    case SLOW:    return ms % 2000 < 1000;
    case FLASH_1: return flashes(1, ms);
    case FLASH_2: return flashes(2, ms);
    case FLASH_3: return flashes(3, ms);
    }
    return false;
}

static void led_task(void *arg)
{
    pattern_t current = OFF;
    unsigned ms = 0;
    for (;;) {
        pattern_t next = choose(s_keyboard, s_computer, s_hold);
        if (next != current) {
            current = next;
            ms = 0;
        }
        gpio_set_level(LED_GPIO, level(current, ms));
        vTaskDelay(pdMS_TO_TICKS(TICK_MS));
        ms += TICK_MS;
    }
}

void status_led_start(void)
{
    gpio_reset_pin(LED_GPIO);
    gpio_set_direction(LED_GPIO, GPIO_MODE_OUTPUT);
    xTaskCreate(led_task, "led", 2048, NULL, 2, NULL);
}

void status_led_keyboard(link_state_t state)
{
    s_keyboard = state;
}

void status_led_computer(link_state_t state)
{
    s_computer = state;
}

void status_led_hold(hold_t hold)
{
    s_hold = hold;
}
