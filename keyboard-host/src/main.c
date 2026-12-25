#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "a1644_report.h"
#include "bluetooth.h"
#include "driver/gpio.h"
#include "esp_gap_bt_api.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "kb_host.h"
#include "keymap.h"
#include "status_led.h"

#define BOOT_BUTTON GPIO_NUM_0
#define FORGET_HOLD_MS 3000

typedef struct {
    uint8_t len;
    uint8_t data[32];
} report_t;

static QueueHandle_t s_reports;

static void on_report(const uint8_t *data, size_t len)
{
    report_t report = {.len = len > sizeof(report.data) ? sizeof(report.data) : len};
    memcpy(report.data, data, report.len);
    xQueueSend(s_reports, &report, 0);
}

// Nothing to do: this firmware only prints what the keyboard sends.
static void on_lost(void)
{
}

static void print_key(uint8_t usage, bool down)
{
    const char *name = key_name(usage);
    printf("  %s %s (0x%02x)\n", down ? "down" : "up  ", name ? name : "?", usage);
}

static bool contains(const uint8_t *keys, uint8_t usage)
{
    return memchr(keys, usage, A1644_KEY_COUNT) != NULL;
}

static void print_changes(const a1644_report_t *report)
{
    static uint8_t prev_mods, prev_keys[A1644_KEY_COUNT], prev_extra;
    uint8_t mods = report->modifiers;
    const uint8_t *keys = report->keys;
    uint8_t extra = report->extra;

    for (int bit = 0; bit < 8; bit++) {
        if ((mods ^ prev_mods) & (1 << bit)) {
            print_key(0xE0 + bit, mods & (1 << bit));
        }
    }
    for (int i = 0; i < A1644_KEY_COUNT; i++) {
        if (prev_keys[i] && !contains(keys, prev_keys[i])) {
            print_key(prev_keys[i], false);
        }
    }
    for (int i = 0; i < A1644_KEY_COUNT; i++) {
        if (keys[i] && !contains(prev_keys, keys[i])) {
            print_key(keys[i], true);
        }
    }
    if ((extra ^ prev_extra) & A1644_EJECT) {
        printf("  %s Eject\n", extra & A1644_EJECT ? "down" : "up  ");
    }
    if ((extra ^ prev_extra) & A1644_FN) {
        printf("  %s Fn\n", extra & A1644_FN ? "down" : "up  ");
    }
    prev_mods = mods;
    prev_extra = extra;
    memcpy(prev_keys, keys, A1644_KEY_COUNT);
}

static void button_task(void *arg)
{
    int held_ms = 0;
    gpio_reset_pin(BOOT_BUTTON); // input with pull-up
    gpio_set_direction(BOOT_BUTTON, GPIO_MODE_INPUT);
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(50));
        held_ms = gpio_get_level(BOOT_BUTTON) == 0 ? held_ms + 50 : 0;
        if (held_ms >= FORGET_HOLD_MS) {
            kb_host_forget();
        }
    }
}

void app_main(void)
{
    s_reports = xQueueCreate(32, sizeof(report_t));
    assert(s_reports);
    status_led_start();
    bluetooth_start(ESP_BT_MODE_CLASSIC_BT);
    ESP_ERROR_CHECK(esp_bt_gap_set_device_name("ESP32 Keyboard Host"));
    kb_host_start(on_report, on_lost);
    xTaskCreate(button_task, "button", 3072, NULL, 3, NULL);

    report_t report;
    for (;;) {
        if (xQueueReceive(s_reports, &report, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        printf("report:");
        for (int i = 0; i < report.len; i++) {
            printf(" %02x", report.data[i]);
        }
        printf("\n");
        const a1644_report_t *keys = a1644_key_report(report.data, report.len);
        if (keys) {
            print_changes(keys);
        }
    }
}
