#include <inttypes.h>

#include "apple_keys.h"
#include "bluetooth.h"
#include "boot_button.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "kb_device.h"
#include "kb_host.h"
#include "status_led.h"

static const char *TAG = "bridge";

#define HOLD_COMPUTER_MS 3000
#define HOLD_KEYBOARD_MS 8000
#define STATS_MS 10000
#define SEND_ATTEMPTS 5

typedef struct {
    kb_report_t report;
    int64_t time_us;
} item_t;

static QueueHandle_t s_queue;
static volatile uint32_t s_dropped; // since the start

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
    const a1644_report_t *keys = a1644_key_report(data, len);
    if (keys) {
        kb_report_t report = apple_keys_translate(keys);
        enqueue(&report);
    }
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

// Counts and timing since the last log, never which keys were pressed. The time
// ends when Bluetooth accepts a report; the wait for the computer comes on top.
typedef struct {
    uint32_t sent;
    uint32_t failed;
    int64_t total_us;
    int64_t max_us;
} stats_t;

static void stats_add(stats_t *stats, esp_err_t err, int64_t took_us)
{
    if (err == ESP_OK) {
        stats->sent++;
        stats->total_us += took_us;
        stats->max_us = took_us > stats->max_us ? took_us : stats->max_us;
    } else if (err != ESP_ERR_INVALID_STATE) {
        stats->failed++;
    }
}

static void stats_log(const stats_t *stats)
{
    static uint32_t dropped_before;
    uint32_t dropped = s_dropped;
    ESP_LOGI(TAG, "sent %" PRIu32 ", failed %" PRIu32 ", dropped %" PRIu32
             ", handed to Bluetooth after avg %lld us, max %lld us",
             stats->sent, stats->failed, dropped - dropped_before,
             stats->sent ? stats->total_us / stats->sent : 0, stats->max_us);
    dropped_before = dropped;
    ESP_LOGI(TAG, "free RAM %u, lowest %u, largest block %u",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
}

// Passes keys on. Keys pressed while no computer is connected are discarded.
static void forward_task(void *arg)
{
    stats_t stats = {0};
    int64_t last_log = esp_timer_get_time();
    item_t item;
    for (;;) {
        if (xQueueReceive(s_queue, &item, pdMS_TO_TICKS(STATS_MS)) == pdTRUE) {
            esp_err_t err = send_with_retry(&item.report);
            stats_add(&stats, err, esp_timer_get_time() - item.time_us);
        }
        int64_t now = esp_timer_get_time();
        if (now - last_log >= STATS_MS * 1000LL) {
            stats_log(&stats);
            stats = (stats_t){0};
            last_log = now;
        }
    }
}

// Short press: accept a pairing. Hold 3 s and let go: forget the computer.
// Hold 8 s and let go: forget the keyboard.
static void handle_button(void)
{
    for (;;) {
        boot_button_t button = boot_button_poll();
        hold_t hold = button.held_ms >= HOLD_KEYBOARD_MS   ? HOLD_KEYBOARD
                      : button.held_ms >= HOLD_COMPUTER_MS ? HOLD_COMPUTER
                                                           : HOLD_NONE;
        status_led_hold(hold);
        if (!button.released) {
            continue;
        }
        if (hold == HOLD_KEYBOARD) {
            kb_host_forget();
        } else if (hold == HOLD_COMPUTER) {
            kb_device_forget();
        } else {
            kb_device_confirm_pairing();
        }
    }
}

void app_main(void)
{
    boot_button_start();
    s_queue = xQueueCreate(32, sizeof(item_t));
    assert(s_queue);
    status_led_start();
    bluetooth_start(ESP_BT_MODE_BTDM);
    kb_device_start();
    kb_host_start(on_report);
    xTaskCreate(forward_task, "forward", 4096, NULL, 6, NULL);
    handle_button();
}
