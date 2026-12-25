#include "status_led.h"

#include <stdbool.h>
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define LED_GPIO GPIO_NUM_2
#define TICK_MS 50

static volatile led_pattern_t s_pattern = LED_SEARCHING;

static bool led_level(led_pattern_t pattern, unsigned ms)
{
    switch (pattern) {
    case LED_SEARCHING: return ms % 2000 < 1000;
    case LED_PAIRING:   return ms % 200 < 100;
    case LED_CONNECTED: return true;
    case LED_ERROR:
        ms %= 1500;
        return ms < 100 || (ms >= 250 && ms < 350);
    }
    return false;
}

static void led_task(void *arg)
{
    led_pattern_t current = s_pattern;
    unsigned ms = 0;
    for (;;) {
        if (current != s_pattern) {
            current = s_pattern;
            ms = 0;
        }
        gpio_set_level(LED_GPIO, led_level(current, ms));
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

void status_led_set(led_pattern_t pattern)
{
    s_pattern = pattern;
}
