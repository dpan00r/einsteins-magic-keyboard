#include "boot_button.h"

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define BUTTON_GPIO GPIO_NUM_0
#define POLL_MS 20
#define MIN_PRESS_MS (2 * POLL_MS) // shorter is contact bounce

void boot_button_start(void)
{
    gpio_reset_pin(BUTTON_GPIO); // input with pull-up
    gpio_set_direction(BUTTON_GPIO, GPIO_MODE_INPUT);
}

boot_button_t boot_button_poll(void)
{
    static int held_ms;
    vTaskDelay(pdMS_TO_TICKS(POLL_MS));
    if (gpio_get_level(BUTTON_GPIO) == 0) {
        held_ms += POLL_MS;
        return (boot_button_t){.held_ms = held_ms};
    }
    boot_button_t button = {.held_ms = held_ms, .released = held_ms >= MIN_PRESS_MS};
    held_ms = 0;
    return button;
}
