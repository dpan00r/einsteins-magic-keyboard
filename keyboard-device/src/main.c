#include "bluetooth.h"
#include "boot_button.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "kb_device.h"
#include "status_led.h"

static const char *TAG = "main";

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
    for (;;) {
        boot_button_t button = boot_button_poll();
        if (button.held_ms >= FORGET_HOLD_MS) {
            kb_device_forget();
        }
        if (button.released && !kb_device_confirm_pairing()) {
            type_test_word();
        }
    }
}

void app_main(void)
{
    boot_button_start();
    status_led_start();
    bluetooth_start(ESP_BT_MODE_BLE);
    kb_device_start();
    handle_button();
}
