#include <inttypes.h>

#include "apple_keys.h"
#include "assistant.h"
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
#include "makes_sense_data.h"
#include "status_led.h"

static const char *TAG = "bridge";

#define HOLD_COMPUTER_MS 3000
#define HOLD_KEYBOARD_MS 8000
#define STATS_MS 10000
// 10 ms apart. Bluetooth refuses reports while its buffer is full, which happens
// when the model types much at once; a lost one would be a wrong letter.
#define SEND_ATTEMPTS 100
#define WORK_MS 2 // how often the model looks for work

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

// Counts and timing since the last log, never which keys were pressed.
typedef struct {
    uint32_t count;
    int64_t total_us;
    int64_t max_us;
} timing_t;

typedef struct {
    timing_t keys;    // from a report of the A1644 until Bluetooth has accepted it
    timing_t reports; // handing one report to Bluetooth, also those the model types
    uint32_t failed;
} stats_t;

// Only used in forward_task.
static stats_t s_stats;

static void timing_add(timing_t *timing, int64_t since_us)
{
    int64_t took_us = esp_timer_get_time() - since_us;
    timing->count++;
    timing->total_us += took_us;
    timing->max_us = took_us > timing->max_us ? took_us : timing->max_us;
}

static void timing_log(const char *name, const timing_t *timing)
{
    ESP_LOGI(TAG, "%s: %" PRIu32 ", avg %lld us, max %lld us", name, timing->count,
             timing->count ? timing->total_us / timing->count : 0, timing->max_us);
}

static bool send_with_retry(const kb_report_t *report)
{
    int64_t start = esp_timer_get_time();
    esp_err_t err = kb_device_send(report);
    for (int i = 1; i < SEND_ATTEMPTS && err != ESP_OK && err != ESP_ERR_INVALID_STATE; i++) {
        vTaskDelay(pdMS_TO_TICKS(10));
        err = kb_device_send(report);
    }
    if (err == ESP_OK) {
        timing_add(&s_stats.reports, start);
    } else if (err != ESP_ERR_INVALID_STATE) {
        s_stats.failed++;
    }
    return err == ESP_OK;
}

static void stats_log(void)
{
    static uint32_t dropped_before;
    uint32_t dropped = s_dropped;
    timing_log("keys", &s_stats.keys);
    timing_log("reports", &s_stats.reports);
    ESP_LOGI(TAG, "failed %" PRIu32 ", dropped %" PRIu32, s_stats.failed, dropped - dropped_before);
    dropped_before = dropped;
    ESP_LOGI(TAG, "free RAM %u, lowest %u, largest block %u",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    ESP_LOGI(TAG, "free stack %u", (unsigned)uxTaskGetStackHighWaterMark(NULL));
}

static uint32_t clock_ms(void)
{
    return esp_timer_get_time() / 1000;
}

// Passes keys on, and lets the model work between them. Keys pressed while no
// computer is connected are discarded.
static void forward_task(void *arg)
{
    if (!assistant_start(ms_model_data, ms_words_data, ms_guard_data, send_with_retry, clock_ms)) {
        ESP_LOGE(TAG, "the model cannot be read, so keys only pass through");
    }
    uint32_t dropped = 0;
    int64_t last_log = esp_timer_get_time();
    for (;;) {
        item_t item;
        TickType_t wait = assistant_work() ? 0 : pdMS_TO_TICKS(WORK_MS);
        if (xQueueReceive(s_queue, &item, wait) == pdTRUE) {
            if (dropped != s_dropped) {
                dropped = s_dropped;
                assistant_forget();
            }
            assistant_report(&item.report, item.time_us / 1000, kb_device_caps_lock());
            timing_add(&s_stats.keys, item.time_us);
        }
        int64_t now = esp_timer_get_time();
        if (now - last_log >= STATS_MS * 1000LL) {
            stats_log();
            s_stats = (stats_t){0};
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
    // On core 1: Bluetooth runs on core 0.
    xTaskCreatePinnedToCore(forward_task, "forward", 8192, NULL, 6, NULL, 1);
    handle_button();
}
