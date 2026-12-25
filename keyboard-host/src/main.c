#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "kb_host.h"
#include "keymap.h"
#include "nvs_flash.h"
#include "status_led.h"

#define BOOT_BUTTON GPIO_NUM_0
#define FORGET_HOLD_MS 3000

// Expected key report: ID 1, modifiers, reserved, six keys, then an optional
// byte with Eject (bit 0) and Fn (bit 1). Raw bytes are printed too, because
// this layout has not been confirmed on the A1644 over Bluetooth yet.
#define KEY_REPORT_ID 0x01
#define KEY_REPORT_MIN_LEN 9
#define KEY_COUNT 6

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

static void print_key(uint8_t usage, bool down)
{
    const char *name = key_name(usage);
    printf("  %s %s (0x%02x)\n", down ? "down" : "up  ", name ? name : "?", usage);
}

static bool contains(const uint8_t *keys, uint8_t usage)
{
    return memchr(keys, usage, KEY_COUNT) != NULL;
}

static void print_changes(const report_t *report)
{
    static uint8_t prev_mods, prev_keys[KEY_COUNT], prev_extra;
    uint8_t mods = report->data[1];
    const uint8_t *keys = &report->data[3];
    uint8_t extra = report->len > KEY_REPORT_MIN_LEN ? report->data[KEY_REPORT_MIN_LEN] : 0;

    if (keys[0] == 0x01) { // too many keys held: the report has no key data
        return;
    }
    for (int bit = 0; bit < 8; bit++) {
        if ((mods ^ prev_mods) & (1 << bit)) {
            print_key(0xE0 + bit, mods & (1 << bit));
        }
    }
    for (int i = 0; i < KEY_COUNT; i++) {
        if (prev_keys[i] && !contains(keys, prev_keys[i])) {
            print_key(prev_keys[i], false);
        }
    }
    for (int i = 0; i < KEY_COUNT; i++) {
        if (keys[i] && !contains(prev_keys, keys[i])) {
            print_key(keys[i], true);
        }
    }
    if ((extra ^ prev_extra) & 0x01) {
        printf("  %s Eject\n", extra & 0x01 ? "down" : "up  ");
    }
    if ((extra ^ prev_extra) & 0x02) {
        printf("  %s Fn\n", extra & 0x02 ? "down" : "up  ");
    }
    prev_mods = mods;
    prev_extra = extra;
    memcpy(prev_keys, keys, KEY_COUNT);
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
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    s_reports = xQueueCreate(32, sizeof(report_t));
    assert(s_reports);
    status_led_start();
    kb_host_start(on_report);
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
        if (report.len >= KEY_REPORT_MIN_LEN && report.data[0] == KEY_REPORT_ID) {
            print_changes(&report);
        }
    }
}
