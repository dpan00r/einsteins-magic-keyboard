#include <inttypes.h>
#include <stdbool.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "kb_device.h"
#include "kb_host.h"
#include "nvs_flash.h"
#include "status_led.h"

static const char *TAG = "bridge";

#define BOOT_BUTTON GPIO_NUM_0
#define POLL_MS 20
#define HOLD_COMPUTER_MS 3000
#define HOLD_KEYBOARD_MS 8000
#define STATS_MS 10000
#define SEND_ATTEMPTS 5

// The A1644's key report: ID 1, modifiers, reserved, six keys, then a byte with
// Eject and Fn, which is not forwarded.
#define KEY_REPORT_ID 0x01
#define KEY_REPORT_MIN_LEN 9

typedef struct {
    kb_report_t report;
    int64_t time_us;
} item_t;

static QueueHandle_t s_queue;
static volatile uint32_t s_dropped;

// Every report lists all keys held, so if the queue is full the oldest one is
// dropped: the last report must arrive, or a key would stay down.
// Only called from the Bluetooth task.
static void enqueue(const kb_report_t *report)
{
    item_t item = {.report = *report, .time_us = esp_timer_get_time()};
    while (xQueueSend(s_queue, &item, 0) != pdTRUE) {
        item_t oldest;
        if (xQueueReceive(s_queue, &oldest, 0) == pdTRUE) {
            s_dropped++;
        }
    }
}

static void on_report(const uint8_t *data, size_t len)
{
    if (len < KEY_REPORT_MIN_LEN || data[0] != KEY_REPORT_ID) {
        return;
    }
    kb_report_t report = {.modifiers = data[1]};
    memcpy(report.keys, &data[3], sizeof(report.keys));
    enqueue(&report);
}

// The keyboard can no longer say that its keys were released.
static void on_keyboard_lost(void)
{
    enqueue(&(kb_report_t){0});
}

static esp_err_t send_with_retry(const kb_report_t *report)
{
    esp_err_t err = kb_device_send(report);
    for (int i = 1; i < SEND_ATTEMPTS && err != ESP_OK && err != ESP_ERR_INVALID_STATE; i++) {
        vTaskDelay(pdMS_TO_TICKS(10));
        err = kb_device_send(report);
    }
    return err;
}

// Passes keys on. Keys pressed while no computer is connected are discarded.
// Logs only counts and timing, never which keys were pressed.
static void forward_task(void *arg)
{
    uint32_t sent = 0, failed = 0;
    int64_t total_us = 0, max_us = 0, last_log = esp_timer_get_time();
    item_t item;
    for (;;) {
        if (xQueueReceive(s_queue, &item, pdMS_TO_TICKS(STATS_MS)) == pdTRUE) {
            esp_err_t err = send_with_retry(&item.report);
            if (err == ESP_OK) {
                int64_t took = esp_timer_get_time() - item.time_us;
                total_us += took;
                max_us = took > max_us ? took : max_us;
                sent++;
            } else if (err != ESP_ERR_INVALID_STATE) {
                failed++;
            }
        }
        int64_t now = esp_timer_get_time();
        if (now - last_log < STATS_MS * 1000LL) {
            continue;
        }
        last_log = now;
        ESP_LOGI(TAG, "sent %" PRIu32 ", failed %" PRIu32 ", dropped %" PRIu32
                 ", delay avg %lld us, max %lld us",
                 sent, failed, s_dropped, sent ? total_us / sent : 0, max_us);
        ESP_LOGI(TAG, "free RAM %u, lowest %u, largest block %u",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
                 (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
        sent = failed = 0;
        total_us = max_us = 0;
    }
}

// Short press: accept a pairing. Hold 3 s and let go: forget the computer.
// Hold 8 s and let go: forget the keyboard.
static void handle_button(void)
{
    int held_ms = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
        hold_t hold = held_ms >= HOLD_KEYBOARD_MS   ? HOLD_KEYBOARD
                      : held_ms >= HOLD_COMPUTER_MS ? HOLD_COMPUTER
                                                    : HOLD_NONE;
        status_led_hold(hold);
        if (gpio_get_level(BOOT_BUTTON) == 0) {
            held_ms += POLL_MS;
            continue;
        }
        if (hold == HOLD_KEYBOARD) {
            kb_host_forget();
        } else if (hold == HOLD_COMPUTER) {
            kb_device_forget();
        } else if (held_ms >= 2 * POLL_MS) {
            kb_device_confirm_pairing();
        }
        held_ms = 0;
    }
}

static void bluetooth_start(void)
{
    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_bt_controller_init(&bt_cfg));
    ESP_ERROR_CHECK(esp_bt_controller_enable(ESP_BT_MODE_BTDM));
    esp_bluedroid_config_t bluedroid_cfg = BT_BLUEDROID_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_bluedroid_init_with_cfg(&bluedroid_cfg));
    ESP_ERROR_CHECK(esp_bluedroid_enable());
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
    s_queue = xQueueCreate(32, sizeof(item_t));
    assert(s_queue);
    status_led_start();
    bluetooth_start();
    kb_device_start();
    kb_host_start(on_report, on_keyboard_lost);
    xTaskCreate(forward_task, "forward", 4096, NULL, 6, NULL);
    handle_button();
}
