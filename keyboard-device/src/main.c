#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "kb_device.h"
#include "nvs_flash.h"
#include "status_led.h"

static const char *TAG = "main";

#define BOOT_BUTTON GPIO_NUM_0
#define POLL_MS 20
#define FORGET_HOLD_MS 3000

// "hello" as HID key codes. These letters are in the same place on QWERTY and
// QWERTZ keyboards.
static const uint8_t TEST_KEYS[] = {0x0B, 0x08, 0x0F, 0x0F, 0x12};

static void type_test_word(void)
{
    ESP_LOGI(TAG, "typing \"hello\"");
    for (size_t i = 0; i < sizeof(TEST_KEYS); i++) {
        kb_report_t down = {.keys = {TEST_KEYS[i]}};
        kb_report_t up = {0};
        esp_err_t err = kb_device_send(&down);
        vTaskDelay(pdMS_TO_TICKS(20));
        if (err == ESP_OK) {
            err = kb_device_send(&up);
        }
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "could not send: %s", esp_err_to_name(err));
            return;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

// Short press: accept a pairing, or type the test word. Long press: forget.
static void handle_button(void)
{
    int held_ms = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
        if (gpio_get_level(BOOT_BUTTON) == 0) {
            held_ms += POLL_MS;
            if (held_ms >= FORGET_HOLD_MS) {
                kb_device_forget();
            }
            continue;
        }
        if (held_ms >= 2 * POLL_MS && !kb_device_confirm_pairing()) {
            type_test_word();
        }
        held_ms = 0;
    }
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    gpio_reset_pin(BOOT_BUTTON); // input with pull-up
    gpio_set_direction(BOOT_BUTTON, GPIO_MODE_INPUT);
    status_led_start();
    kb_device_start();
    handle_button();
}
