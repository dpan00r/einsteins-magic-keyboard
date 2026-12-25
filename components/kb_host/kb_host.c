#include "kb_host.h"

#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "a1644_report.h"
#include "esp_bt_device.h"
#include "esp_check.h"
#include "esp_gap_bt_api.h"
#include "esp_hidh_api.h"
#include "esp_log.h"
#include "esp_sdp_api.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs.h"
#include "scan_log.h"
#include "status_led.h"

static const char *TAG = "kb_host";

// The only keyboard this firmware may pair with: Magic Keyboard A1644.
// Everything else is refused, including the A3203 (004C:0320) in daily use.
#define ALLOWED_VENDOR 0x004C
#define ALLOWED_PRODUCT 0x0267

#define COD_MINOR_KEYBOARD_BIT 0x10
#define INQUIRY_LEN 8 // units of 1.28 s
#define MAX_REJECTED 8
#define MAX_BONDS 15

typedef enum { EV_FOUND, EV_SCAN_DONE, EV_DEVICE_ID, EV_AUTH, EV_OPEN, EV_CLOSE } ev_type_t;

typedef struct {
    ev_type_t type;
    esp_bd_addr_t bda;
    bool ok;
    uint16_t vendor;
    uint16_t product;
} ev_t;

static QueueHandle_t s_events;
static kb_report_cb_t s_on_report;

// The approved keyboard. Written by the control task before it connects.
static esp_bd_addr_t s_target;
static volatile bool s_has_target;
static volatile bool s_paired;
static volatile uint8_t s_handle;
static volatile bool s_connected;

static void set_target(const uint8_t *bda)
{
    memcpy(s_target, bda, ESP_BD_ADDR_LEN);
    s_has_target = true;
}

static bool is_target(const uint8_t *bda)
{
    return s_has_target && memcmp(bda, s_target, ESP_BD_ADDR_LEN) == 0;
}

// Pairing is only open until it first succeeds. Otherwise a device that copies
// the keyboard's address could replace the pairing.
static bool may_pair(const uint8_t *bda)
{
    return is_target(bda) && !s_paired;
}

static void post(const ev_t *ev)
{
    if (xQueueSend(s_events, ev, 0) != pdTRUE) {
        ESP_LOGE(TAG, "event queue full, lost event %d", ev->type);
    }
}

static void set_connectable(bool on)
{
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_bt_gap_set_scan_mode(
        on ? ESP_BT_CONNECTABLE : ESP_BT_NON_CONNECTABLE, ESP_BT_NON_DISCOVERABLE));
}

/* ---------- Saved keyboard ---------- */

// ESP_ERR_NVS_NOT_FOUND means that no keyboard is saved. Any other error means
// that this is unknown.
static esp_err_t load_saved(esp_bd_addr_t bda)
{
    nvs_handle_t nvs;
    size_t len = ESP_BD_ADDR_LEN;
    esp_err_t err = nvs_open("kb_host", NVS_READONLY, &nvs);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_get_blob(nvs, "bda", bda, &len);
    nvs_close(nvs);
    return err == ESP_OK && len != ESP_BD_ADDR_LEN ? ESP_ERR_INVALID_SIZE : err;
}

static void save(const uint8_t *bda)
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open("kb_host", NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        err = nvs_set_blob(nvs, "bda", bda, ESP_BD_ADDR_LEN);
        if (err == ESP_OK) {
            err = nvs_commit(nvs);
        }
        nvs_close(nvs);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "could not save the keyboard: %s", esp_err_to_name(err));
    }
}

// Reads the stored pairings and returns how many there are.
static int list_bonds(esp_bd_addr_t list[MAX_BONDS])
{
    int count = MAX_BONDS;
    if (esp_bt_gap_get_bond_device_num() <= 0 ||
        esp_bt_gap_get_bond_device_list(&count, list) != ESP_OK) {
        return 0;
    }
    return count;
}

// Removes every stored pairing except keep (NULL removes all).
static void prune_bonds(const uint8_t *keep)
{
    esp_bd_addr_t list[MAX_BONDS];
    int count = list_bonds(list);
    for (int i = 0; i < count; i++) {
        if (!keep || memcmp(list[i], keep, ESP_BD_ADDR_LEN) != 0) {
            esp_bt_gap_remove_bond_device(list[i]);
        }
    }
}

static bool is_bonded(const uint8_t *bda)
{
    esp_bd_addr_t list[MAX_BONDS];
    int count = list_bonds(list);
    for (int i = 0; i < count; i++) {
        if (memcmp(list[i], bda, ESP_BD_ADDR_LEN) == 0) {
            return true;
        }
    }
    return false;
}

void kb_host_forget(void)
{
    ESP_LOGW(TAG, "forgetting the saved keyboard and restarting");
    nvs_handle_t nvs;
    esp_err_t err = nvs_open("kb_host", NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        err = nvs_erase_all(nvs);
        if (err == ESP_OK) {
            err = nvs_commit(nvs);
        }
        nvs_close(nvs);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "could not erase the saved keyboard: %s", esp_err_to_name(err));
    }
    prune_bonds(NULL);
    vTaskDelay(pdMS_TO_TICKS(1000)); // bond removal finishes in the background
    esp_restart();
}

/* ---------- Bluetooth callbacks ---------- */

static void on_discovery_result(esp_bt_gap_cb_param_t *param)
{
    scan_log(param);

    uint32_t cod = 0;
    for (int i = 0; i < param->disc_res.num_prop; i++) {
        if (param->disc_res.prop[i].type == ESP_BT_GAP_DEV_PROP_COD) {
            memcpy(&cod, param->disc_res.prop[i].val, sizeof(cod));
        }
    }
    if (esp_bt_gap_get_cod_major_dev(cod) != ESP_BT_COD_MAJOR_DEV_PERIPHERAL ||
        !(esp_bt_gap_get_cod_minor_dev(cod) & COD_MINOR_KEYBOARD_BIT)) {
        return;
    }
    ev_t ev = {.type = EV_FOUND};
    memcpy(ev.bda, param->disc_res.bda, ESP_BD_ADDR_LEN);
    post(&ev);
}

static void gap_cb(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *param)
{
    switch (event) {
    case ESP_BT_GAP_DISC_RES_EVT:
        on_discovery_result(param);
        break;
    case ESP_BT_GAP_DISC_STATE_CHANGED_EVT:
        if (param->disc_st_chg.state == ESP_BT_GAP_DISCOVERY_STOPPED) {
            post(&(ev_t){.type = EV_SCAN_DONE});
        }
        break;
    case ESP_BT_GAP_KEY_NOTIF_EVT:
        if (may_pair(param->key_notif.bda)) {
            status_led_keyboard(LINK_PAIRING);
            printf("\n*** On the A1644, type %06" PRIu32 " and press Return ***\n\n",
                   param->key_notif.passkey);
        }
        break;
    case ESP_BT_GAP_CFM_REQ_EVT: {
        bool allow = may_pair(param->cfm_req.bda);
        ESP_LOGI(TAG, "pairing without a typed code: %s", allow ? "accepted" : "refused");
        esp_bt_gap_ssp_confirm_reply(param->cfm_req.bda, allow);
        break;
    }
    case ESP_BT_GAP_KEY_REQ_EVT:
        // Would need a code typed on the ESP32, which has no keys.
        esp_bt_gap_ssp_passkey_reply(param->key_req.bda, false, 0);
        break;
    case ESP_BT_GAP_PIN_REQ_EVT: {
        // The old way of pairing, which the A1644 does not use.
        esp_bt_pin_code_t pin = {0};
        esp_bt_gap_pin_reply(param->pin_req.bda, false, 0, pin);
        break;
    }
    case ESP_BT_GAP_AUTH_CMPL_EVT: {
        ev_t ev = {.type = EV_AUTH, .ok = param->auth_cmpl.stat == ESP_BT_STATUS_SUCCESS};
        memcpy(ev.bda, param->auth_cmpl.bda, ESP_BD_ADDR_LEN);
        ESP_LOGI(TAG, "authentication %s (status %d)", ev.ok ? "succeeded" : "failed",
                 param->auth_cmpl.stat);
        if (is_target(ev.bda)) {
            post(&ev);
        } else if (ev.ok) {
            esp_bt_gap_remove_bond_device(ev.bda);
        }
        break;
    }
    case ESP_BT_GAP_MODE_CHG_EVT:
        // In sniff mode the keyboard can only send once per interval.
        if (is_target(param->mode_chg.bda)) {
            ESP_LOGI(TAG, "keyboard link mode %d, interval %u us", param->mode_chg.mode,
                     param->mode_chg.interval * 625U);
        }
        break;
    default:
        break;
    }
}

static void sdp_cb(esp_sdp_cb_event_t event, esp_sdp_cb_param_t *param)
{
    if (event != ESP_SDP_SEARCH_COMP_EVT) {
        return;
    }
    ev_t ev = {.type = EV_DEVICE_ID};
    memcpy(ev.bda, param->search.remote_addr, ESP_BD_ADDR_LEN);
    if (param->search.status == ESP_SDP_SUCCESS) {
        for (int i = 0; i < param->search.record_count; i++) {
            const esp_bluetooth_sdp_record_t *rec = &param->search.records[i];
            if (rec->hdr.type == ESP_SDP_TYPE_DIP_SERVER) {
                ev.ok = true;
                ev.vendor = rec->dip.vendor;
                ev.product = rec->dip.product;
                break;
            }
        }
    }
    post(&ev);
}

static void on_open(esp_hidh_cb_param_t *param)
{
    // CONNECTING is an intermediate state; the result comes in a later event.
    if (param->open.status == ESP_HIDH_OK &&
        param->open.conn_status == ESP_HIDH_CONN_STATE_CONNECTING) {
        return;
    }
    ev_t ev = {
        .type = EV_OPEN,
        .ok = param->open.status == ESP_HIDH_OK &&
              param->open.conn_status == ESP_HIDH_CONN_STATE_CONNECTED,
    };
    memcpy(ev.bda, param->open.bd_addr, ESP_BD_ADDR_LEN);
    if (!is_target(ev.bda)) {
        // The stack accepts incoming connections from any HID device.
        if (ev.ok) {
            ESP_LOGW(TAG, "refused connection from " ESP_BD_ADDR_STR, ESP_BD_ADDR_HEX(ev.bda));
            esp_bt_hid_host_disconnect(ev.bda);
        }
        return;
    }
    if (ev.ok) {
        s_handle = param->open.handle;
        s_connected = true;
    } else {
        ESP_LOGW(TAG, "connection failed (status %d)", param->open.status);
    }
    post(&ev);
}

static void hid_cb(esp_hidh_cb_event_t event, esp_hidh_cb_param_t *param)
{
    switch (event) {
    case ESP_HIDH_OPEN_EVT:
        on_open(param);
        break;
    case ESP_HIDH_CLOSE_EVT:
        if (param->close.conn_status == ESP_HIDH_CONN_STATE_DISCONNECTED && s_connected &&
            param->close.handle == s_handle) {
            s_connected = false;
            // The keyboard can no longer say that its keys were released.
            const a1644_report_t released = {.id = A1644_KEY_REPORT_ID};
            s_on_report((const uint8_t *)&released, sizeof(released));
            ESP_LOGI(TAG, "keyboard disconnected (reason %d)", param->close.reason);
            post(&(ev_t){.type = EV_CLOSE});
        }
        break;
    case ESP_HIDH_GET_DSCP_EVT:
        if (param->dscp.status == ESP_HIDH_OK && param->dscp.dl_len > 0) {
            ESP_LOGI(TAG, "report descriptor of %04x:%04x, %u bytes:", param->dscp.vendor_id,
                     param->dscp.product_id, param->dscp.dl_len);
            ESP_LOG_BUFFER_HEX(TAG, param->dscp.dsc_list, param->dscp.dl_len);
        }
        break;
    case ESP_HIDH_DATA_IND_EVT:
        if (s_connected && param->data_ind.handle == s_handle &&
            param->data_ind.status == ESP_HIDH_OK) {
            s_on_report(param->data_ind.data, param->data_ind.len);
        }
        break;
    default:
        break;
    }
}

/* ---------- Control task ---------- */

// Waits for the next event, until total ticks after start. False on timeout.
static bool next_event(ev_t *ev, TickType_t start, TickType_t total)
{
    TickType_t used = xTaskGetTickCount() - start;
    return used < total && xQueueReceive(s_events, ev, total - used) == pdTRUE;
}

static void remember_target(void)
{
    s_paired = true;
    save(s_target);
    set_connectable(true); // the keyboard may now call back by itself
}

// Waits until the keyboard is connected or the attempt fails.
// Remembers the keyboard as soon as pairing succeeds.
static bool wait_connected(uint32_t timeout_ms)
{
    TickType_t start = xTaskGetTickCount();
    ev_t ev;
    while (next_event(&ev, start, pdMS_TO_TICKS(timeout_ms))) {
        if ((ev.type == EV_AUTH || ev.type == EV_OPEN) && ev.ok && !s_paired) {
            remember_target();
        }
        if (ev.type == EV_AUTH && !ev.ok && s_paired) {
            break; // the caller checks whether the key still exists
        }
        if (ev.type == EV_OPEN) {
            return ev.ok;
        }
    }
    return s_connected;
}

// Keyboards that turned out not to be the A1644. The oldest is overwritten.
static esp_bd_addr_t s_rejected[MAX_REJECTED];
static unsigned s_rejected_count;

static void reject(const uint8_t *bda)
{
    memcpy(s_rejected[s_rejected_count++ % MAX_REJECTED], bda, ESP_BD_ADDR_LEN);
}

static bool is_rejected(const uint8_t *bda)
{
    for (unsigned i = 0; i < s_rejected_count && i < MAX_REJECTED; i++) {
        if (memcmp(s_rejected[i], bda, ESP_BD_ADDR_LEN) == 0) {
            return true;
        }
    }
    return false;
}

// Searches for any keyboard that was not rejected before.
static bool find_keyboard(esp_bd_addr_t out)
{
    ESP_LOGI(TAG, "searching: turn the A1644 on now (if it is already on, off and on again)");
    xQueueReset(s_events);
    if (esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY, INQUIRY_LEN, 0) != ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(2000));
        return false;
    }
    bool found = false;
    ev_t ev;
    while (xQueueReceive(s_events, &ev, pdMS_TO_TICKS(20000)) == pdTRUE &&
           ev.type != EV_SCAN_DONE) {
        if (ev.type == EV_FOUND && !found && !is_rejected(ev.bda)) {
            found = true;
            memcpy(out, ev.bda, ESP_BD_ADDR_LEN);
            esp_bt_gap_cancel_discovery();
        }
    }
    return found;
}

// Reads the device ID. This does not pair.
static bool is_a1644(esp_bd_addr_t bda)
{
    ESP_LOGI(TAG, "found a keyboard at " ESP_BD_ADDR_STR ", checking its ID", ESP_BD_ADDR_HEX(bda));
    ev_t ev = {0};
    if (esp_sdp_search_record(bda, ESP_SDP_BUILD_BT_UUID16(ESP_SDP_UUID_DIP)) == ESP_OK) {
        TickType_t start = xTaskGetTickCount();
        while (next_event(&ev, start, pdMS_TO_TICKS(20000)) && ev.type != EV_DEVICE_ID) {
        }
    }
    if (ev.type != EV_DEVICE_ID || !ev.ok || memcmp(ev.bda, bda, ESP_BD_ADDR_LEN) != 0) {
        ESP_LOGW(TAG, "could not read its ID, not pairing");
        return false;
    }
    if (ev.vendor != ALLOWED_VENDOR || ev.product != ALLOWED_PRODUCT) {
        ESP_LOGW(TAG, "refused %04x:%04x, not the A1644", ev.vendor, ev.product);
        reject(bda);
        return false;
    }
    ESP_LOGI(TAG, "it is the A1644 (%04x:%04x)", ev.vendor, ev.product);
    return true;
}

// Searches until the A1644 is paired. It is then usually connected too.
static void pair_keyboard(void)
{
    esp_bd_addr_t bda;
    while (!s_paired) {
        s_has_target = false;
        status_led_keyboard(LINK_MISSING);
        if (!find_keyboard(bda) || !is_a1644(bda)) {
            continue;
        }
        set_target(bda);
        status_led_keyboard(LINK_PAIRING);
        xQueueReset(s_events);
        esp_bt_hid_host_connect(s_target);
        if (!wait_connected(90000) && !s_paired) {
            ESP_LOGE(TAG, "pairing failed, trying again in 5 seconds");
            status_led_keyboard(LINK_ERROR);
            vTaskDelay(pdMS_TO_TICKS(5000));
        }
    }
}

// Waits until the saved keyboard calls, which it does when switched on or when a
// key is pressed. Never call it: the A1644 then rejects the saved key, and
// ESP-IDF deletes the pairing. False if the key is gone.
static bool wait_for_call(void)
{
    if (!s_connected) {
        ESP_LOGI(TAG, "waiting for the A1644: press a key on it");
    }
    while (!s_connected) {
        if (!is_bonded(s_target)) {
            return false;
        }
        wait_connected(60000);
    }
    return true;
}

static void stay_connected(void)
{
    ev_t ev;
    ESP_LOGI(TAG, "connected");
    status_led_keyboard(LINK_CONNECTED);
    while (s_connected) {
        xQueueReceive(s_events, &ev, pdMS_TO_TICKS(1000));
    }
    status_led_keyboard(LINK_MISSING);
}

// A keyboard is saved but its key is gone: ESP-IDF deletes the key when an
// authentication fails, which any device using the keyboard's address can cause.
// Pairing again by itself would let that device in, so only kb_host_forget, which
// needs the BOOT button, opens pairing again.
static void lock_out(void)
{
    s_has_target = false;
    set_connectable(false);
    status_led_keyboard(LINK_ERROR);
    ESP_LOGE(TAG, "the key of the saved keyboard is missing. Not pairing again until "
                  "the keyboard is forgotten with the BOOT button.");
}

// Gets the keyboard ready to call. False if it is saved but cannot be used.
static bool load_or_pair(void)
{
    esp_bd_addr_t bda;
    esp_err_t err = load_saved(bda);
    prune_bonds(err == ESP_OK ? bda : NULL);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        pair_keyboard();
        return true;
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "could not read the saved keyboard: %s", esp_err_to_name(err));
        return false;
    }
    if (!is_bonded(bda)) {
        return false;
    }
    set_target(bda);
    s_paired = true;
    set_connectable(true);
    ESP_LOGI(TAG, "saved keyboard: " ESP_BD_ADDR_STR, ESP_BD_ADDR_HEX(bda));
    return true;
}

static void control_task(void *arg)
{
    if (load_or_pair()) {
        while (wait_for_call()) {
            stay_connected();
        }
    }
    lock_out();
    vTaskDelete(NULL);
}

void kb_host_start(kb_report_cb_t on_report)
{
    s_on_report = on_report;
    status_led_keyboard(LINK_MISSING);
    s_events = xQueueCreate(32, sizeof(ev_t));
    assert(s_events);

    ESP_ERROR_CHECK(esp_bt_gap_register_callback(gap_cb));
    set_connectable(false);
    esp_bt_io_cap_t iocap = ESP_BT_IO_CAP_IO;
    ESP_ERROR_CHECK(esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE, &iocap, sizeof(iocap)));

    ESP_ERROR_CHECK(esp_sdp_register_callback(sdp_cb));
    ESP_ERROR_CHECK(esp_sdp_init());
    ESP_ERROR_CHECK(esp_bt_hid_host_register_callback(hid_cb));
    ESP_ERROR_CHECK(esp_bt_hid_host_init());
    vTaskDelay(pdMS_TO_TICKS(500)); // both finish starting in the background

    xTaskCreate(control_task, "kb_control", 4096, NULL, 5, NULL);
}
