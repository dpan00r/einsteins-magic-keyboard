#include "kb_device.h"

#include <inttypes.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "esp_gap_ble_api.h"
#include "esp_gatts_api.h"
#include "esp_hidd.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "status_led.h"

static const char *TAG = "kb_device";

#define DEVICE_NAME "Einstein's Magic Keyboard"
#define KEY_REPORT_ID 1
#define MEDIA_REPORT_ID 2
#define MAX_BONDS 15
#define CAPS_LOCK_LIGHT 0x02

// A report waits for the next moment the computer listens, so the interval
// between those moments sets the delay. 15 ms is the fastest a Mac accepted
// (it refused 11.25 ms).
#define INTERVAL 12 // units of 1.25 ms
#define SUPERVISION_TIMEOUT 400 // units of 10 ms
#define MAX_INTERVAL_REQUESTS 5 // per connection: the computer has the last word

static const uint8_t REPORT_MAP[] = {
    0x05, 0x01,       // Usage Page (Generic Desktop)
    0x09, 0x06,       // Usage (Keyboard)
    0xA1, 0x01,       // Collection (Application)
    0x85, KEY_REPORT_ID,
    0x05, 0x07,       //   Usage Page (Keyboard)
    0x19, 0xE0,       //   Modifiers: eight bits
    0x29, 0xE7,
    0x15, 0x00,
    0x25, 0x01,
    0x75, 0x01,
    0x95, 0x08,
    0x81, 0x02,       //   Input (Data, Variable, Absolute)
    0x75, 0x08,       //   Reserved byte
    0x95, 0x01,
    0x81, 0x01,       //   Input (Constant)
    0x05, 0x08,       //   Usage Page (LEDs): five bits, then padding
    0x19, 0x01,
    0x29, 0x05,
    0x75, 0x01,
    0x95, 0x05,
    0x91, 0x02,       //   Output (Data, Variable, Absolute)
    0x75, 0x03,
    0x95, 0x01,
    0x91, 0x01,       //   Output (Constant)
    0x05, 0x07,       //   Usage Page (Keyboard): six keys
    0x19, 0x00,
    0x2A, 0xFF, 0x00,
    0x15, 0x00,
    0x26, 0xFF, 0x00,
    0x75, 0x08,
    0x95, 0x06,
    0x81, 0x00,       //   Input (Data, Array)
    0xC0,             // End Collection

    0x05, 0x0C,       // Usage Page (Consumer)
    0x09, 0x01,       // Usage (Consumer Control)
    0xA1, 0x01,       // Collection (Application)
    0x85, MEDIA_REPORT_ID,
    0x19, 0x00,       //   Any usage up to 0x3FF
    0x2A, 0xFF, 0x03,
    0x15, 0x00,
    0x26, 0xFF, 0x03,
    0x75, 0x10,
    0x95, KB_MEDIA_SLOTS,
    0x81, 0x00,       //   Input (Data, Array)
    0xC0,             // End Collection
};

static esp_hid_raw_report_map_t s_report_maps[] = {
    {.data = REPORT_MAP, .len = sizeof(REPORT_MAP)},
};

static const esp_hid_device_config_t HID_CONFIG = {
    .vendor_id = 0x303A, // Espressif
    .product_id = 0x4B42,
    .version = 0x0100,
    .device_name = DEVICE_NAME,
    .manufacturer_name = "einsteins-magic-keyboard",
    .serial_number = "1",
    .report_maps = s_report_maps,
    .report_maps_len = 1,
};

static uint8_t s_adv_data[] = {
    2, ESP_BLE_AD_TYPE_FLAG, ESP_BLE_ADV_FLAG_GEN_DISC | ESP_BLE_ADV_FLAG_BREDR_NOT_SPT,
    3, ESP_BLE_AD_TYPE_APPEARANCE, 0xC1, 0x03, // keyboard
    3, ESP_BLE_AD_TYPE_16SRV_CMPL, 0x12, 0x18, // HID service
};

static esp_hidd_dev_t *s_dev;
static volatile bool s_paired; // a host is saved, so new pairings are refused
static volatile bool s_ready;  // that host is connected and the link is encrypted
static volatile unsigned s_connections; // counts them, so that a new one is noticed
static volatile bool s_caps_lock;
static volatile bool s_sending;
static volatile bool s_confirm_pending;
static esp_bd_addr_t s_confirm_bda;

// Only used on the Bluetooth task.
static esp_bd_addr_t s_host_bda;
static unsigned s_interval_requests; // sent on this connection

static void advertise(void)
{
    esp_ble_adv_params_t params = {
        .adv_int_min = 0x20, // 20 ms
        .adv_int_max = 0x30, // 30 ms
        .adv_type = ADV_TYPE_IND,
        .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
        .channel_map = ADV_CHNL_ALL,
        .adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
    };
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_ble_gap_start_advertising(&params));
}

/* ---------- Connection interval ---------- */

static void request_interval(void)
{
    if (s_interval_requests >= MAX_INTERVAL_REQUESTS) {
        ESP_LOGW(TAG, "the computer keeps a slow connection, so typing may lag");
        return;
    }
    s_interval_requests++;
    esp_ble_conn_update_params_t params = {
        .min_int = INTERVAL,
        .max_int = INTERVAL,
        .latency = 0, // be ready at every interval, not only at some
        .timeout = SUPERVISION_TIMEOUT,
    };
    memcpy(params.bda, s_host_bda, ESP_BD_ADDR_LEN);
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_ble_gap_update_conn_params(&params));
}

// Also called when the computer changes the interval by itself, which a Mac does
// a few seconds after connecting.
static void on_interval(const struct ble_update_conn_params_evt_param *update)
{
    ESP_LOGI(TAG, "connection interval %u.%02u ms, latency %u (status %d)",
             update->conn_int * 5 / 4, update->conn_int * 125 % 100, update->latency,
             update->status);
    if (update->conn_int > INTERVAL || update->latency > 0) {
        request_interval();
    }
}

/* ---------- Bluetooth callbacks ---------- */

static void on_auth_complete(const esp_ble_auth_cmpl_t *auth)
{
    s_confirm_pending = false;
    if (!auth->success) {
        ESP_LOGW(TAG, "authentication failed (reason 0x%02x)", auth->fail_reason);
        if (s_paired) {
            ESP_LOGW(TAG, "to pair again, remove \"" DEVICE_NAME "\" on the computer and hold "
                          "BOOT for 3 seconds");
        }
        status_led_computer(LINK_ERROR);
        return;
    }
    s_paired = true;
    s_connections++;
    s_ready = true;
    status_led_computer(LINK_CONNECTED);
    ESP_LOGI(TAG, "connected and encrypted");
    s_interval_requests = 0;
    request_interval();
}

static void gap_cb(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param)
{
    switch (event) {
    case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
        if (param->adv_start_cmpl.status == ESP_BT_STATUS_SUCCESS) {
            ESP_LOGI(TAG, "%s", s_paired ? "waiting for the saved computer"
                                         : "ready to pair: look for \"" DEVICE_NAME "\"");
        } else {
            ESP_LOGE(TAG, "advertising failed (status %d)", param->adv_start_cmpl.status);
            status_led_computer(LINK_ERROR);
        }
        break;
    case ESP_GAP_BLE_SEC_REQ_EVT:
        // Only new pairings arrive here; a saved host just resumes encryption.
        esp_ble_gap_security_rsp(param->ble_security.ble_req.bd_addr, !s_paired);
        break;
    case ESP_GAP_BLE_NC_REQ_EVT:
        // Every new pairing ends up here, because pairing without a code is
        // disabled in kb_device_start().
        if (s_paired) {
            ESP_LOGW(TAG, "refused a new pairing: a computer is already saved");
            esp_ble_confirm_reply(param->ble_security.key_notif.bd_addr, false);
            break;
        }
        memcpy(s_confirm_bda, param->ble_security.key_notif.bd_addr, ESP_BD_ADDR_LEN);
        s_confirm_pending = true;
        status_led_computer(LINK_PAIRING);
        printf("\n*** Code %06" PRIu32 ": if the computer shows the same, accept it there and "
               "press BOOT ***\n\n", param->ble_security.key_notif.passkey);
        break;
    case ESP_GAP_BLE_AUTH_CMPL_EVT:
        on_auth_complete(&param->ble_security.auth_cmpl);
        break;
    case ESP_GAP_BLE_UPDATE_CONN_PARAMS_EVT:
        on_interval(&param->update_conn_params);
        break;
    default:
        break;
    }
}

static void hid_cb(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    esp_hidd_event_data_t *param = data;
    switch ((esp_hidd_event_t)id) {
    case ESP_HIDD_START_EVENT:
        advertise();
        break;
    case ESP_HIDD_CONNECT_EVENT:
        ESP_LOGI(TAG, "a device connected, waiting for encryption");
        break;
    case ESP_HIDD_DISCONNECT_EVENT:
        ESP_LOGI(TAG, "disconnected (reason 0x%x)", param->disconnect.reason);
        s_ready = false;
        s_confirm_pending = false;
        status_led_computer(LINK_MISSING);
        advertise();
        break;
    case ESP_HIDD_OUTPUT_EVENT:
        if (param->output.length > 0) {
            s_caps_lock = param->output.data[0] & CAPS_LOCK_LIGHT;
            ESP_LOGI(TAG, "keyboard lights: 0x%02x", param->output.data[0]);
        }
        break;
    default:
        break;
    }
}

// esp_hid waits without a time limit for each report to be handed over, and that
// never completes if the computer disconnects at that moment. This ends the wait.
static void gatts_cb(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if,
                     esp_ble_gatts_cb_param_t *param)
{
    if (event == ESP_GATTS_CONNECT_EVT) {
        memcpy(s_host_bda, param->connect.remote_bda, ESP_BD_ADDR_LEN);
    }
    esp_hidd_gatts_event_handler(event, gatts_if, param);
    if (event == ESP_GATTS_DISCONNECT_EVT && s_sending) {
        esp_ble_gatts_cb_param_t done = {0};
        esp_hidd_gatts_event_handler(ESP_GATTS_CONF_EVT, gatts_if, &done);
    }
}

/* ---------- Public functions ---------- */

bool kb_device_confirm_pairing(void)
{
    if (!s_confirm_pending) {
        return false;
    }
    s_confirm_pending = false;
    esp_ble_confirm_reply(s_confirm_bda, true);
    return true;
}

static esp_err_t send(uint8_t report_id, void *data, size_t len)
{
    s_sending = true;
    esp_err_t err = esp_hidd_dev_input_set(s_dev, 0, report_id, data, len);
    s_sending = false;
    return err;
}

esp_err_t kb_device_send(const kb_report_t *report)
{
    // The media keys the computer has, none on a new connection. They are only
    // sent when they change, so that they do not slow down typing.
    static uint16_t sent_media[KB_MEDIA_SLOTS];
    static unsigned connection;

    if (!s_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    if (connection != s_connections) {
        connection = s_connections;
        memset(sent_media, 0, sizeof(sent_media));
    }
    kb_report_t copy = *report;
    esp_err_t err = send(KEY_REPORT_ID, &copy, offsetof(kb_report_t, media));
    if (err == ESP_OK && memcmp(sent_media, copy.media, sizeof(sent_media)) != 0) {
        err = send(MEDIA_REPORT_ID, copy.media, sizeof(copy.media));
        if (err == ESP_OK) {
            memcpy(sent_media, copy.media, sizeof(sent_media));
        }
    }
    return err;
}

bool kb_device_caps_lock(void)
{
    return s_caps_lock;
}

void kb_device_forget(void)
{
    ESP_LOGW(TAG, "forgetting the saved computer and restarting");
    static esp_ble_bond_dev_t list[MAX_BONDS];
    int count = MAX_BONDS;
    if (esp_ble_get_bond_device_list(&count, list) == ESP_OK) {
        for (int i = 0; i < count; i++) {
            esp_ble_remove_bond_device(list[i].bd_addr);
        }
    }
    vTaskDelay(pdMS_TO_TICKS(1000)); // bond removal finishes in the background
    esp_restart();
}

static void set_security(esp_ble_sm_param_t param, uint8_t value)
{
    ESP_ERROR_CHECK(esp_ble_gap_set_security_param(param, &value, sizeof(value)));
}

void kb_device_start(void)
{
    status_led_computer(LINK_MISSING);
    s_paired = esp_ble_get_bond_device_num() > 0;

    ESP_ERROR_CHECK(esp_ble_gap_register_callback(gap_cb));
    ESP_ERROR_CHECK(esp_ble_gatts_register_callback(gatts_cb));

    // Both sides show a code and must agree. The last setting refuses hosts
    // that ask to pair without one.
    set_security(ESP_BLE_SM_AUTHEN_REQ_MODE, ESP_LE_AUTH_REQ_SC_MITM_BOND);
    set_security(ESP_BLE_SM_IOCAP_MODE, ESP_IO_CAP_IO);
    set_security(ESP_BLE_SM_SET_INIT_KEY, ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
    set_security(ESP_BLE_SM_SET_RSP_KEY, ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
    set_security(ESP_BLE_SM_MAX_KEY_SIZE, 16);
    set_security(ESP_BLE_SM_ONLY_ACCEPT_SPECIFIED_SEC_AUTH,
                 ESP_BLE_ONLY_ACCEPT_SPECIFIED_AUTH_ENABLE);

    // The name does not fit next to the rest, so it goes in the scan response.
    static uint8_t scan_rsp[2 + sizeof(DEVICE_NAME) - 1] = {sizeof(DEVICE_NAME),
                                                            ESP_BLE_AD_TYPE_NAME_CMPL};
    memcpy(&scan_rsp[2], DEVICE_NAME, sizeof(DEVICE_NAME) - 1);
    ESP_ERROR_CHECK(esp_ble_gap_set_device_name(DEVICE_NAME));
    ESP_ERROR_CHECK(esp_ble_gap_config_adv_data_raw(s_adv_data, sizeof(s_adv_data)));
    ESP_ERROR_CHECK(esp_ble_gap_config_scan_rsp_data_raw(scan_rsp, sizeof(scan_rsp)));

    ESP_ERROR_CHECK(esp_hidd_dev_init(&HID_CONFIG, ESP_HID_TRANSPORT_BLE, hid_cb, &s_dev));
}
