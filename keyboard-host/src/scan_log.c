#include "scan_log.h"

#include <inttypes.h>
#include <string.h>

#include "esp_log.h"

static const char *TAG = "scan";

static void *find_prop(const esp_bt_gap_cb_param_t *param, esp_bt_gap_dev_prop_type_t type)
{
    for (int i = 0; i < param->disc_res.num_prop; i++) {
        if (param->disc_res.prop[i].type == type) {
            return param->disc_res.prop[i].val;
        }
    }
    return NULL;
}

static const char *major_name(uint32_t cod)
{
    switch (esp_bt_gap_get_cod_major_dev(cod)) {
    case ESP_BT_COD_MAJOR_DEV_COMPUTER:   return "computer";
    case ESP_BT_COD_MAJOR_DEV_PHONE:      return "phone";
    case ESP_BT_COD_MAJOR_DEV_AV:         return "audio/video";
    case ESP_BT_COD_MAJOR_DEV_PERIPHERAL: return "input device";
    default:                              return "other";
    }
}

// Other devices choose their names, so control characters are replaced: they
// could otherwise send commands to the terminal showing the log.
static void log_name(const uint8_t *bda, const uint8_t *text, size_t len)
{
    char name[ESP_BT_GAP_MAX_BDNAME_LEN + 1];
    len = len < sizeof(name) ? len : sizeof(name) - 1;
    for (size_t i = 0; i < len; i++) {
        name[i] = text[i] < 0x20 || text[i] == 0x7F ? '?' : text[i];
    }
    name[len] = '\0';
    ESP_LOGI(TAG, ESP_BD_ADDR_STR "  name: %s", ESP_BD_ADDR_HEX(bda), name);
}

void scan_log(const esp_bt_gap_cb_param_t *param)
{
    const uint8_t *bda = param->disc_res.bda;

    // A result has a class and signal strength, and often a name in its EIR
    // data. Otherwise the name follows in an event of its own.
    const uint32_t *cod = find_prop(param, ESP_BT_GAP_DEV_PROP_COD);
    const int8_t *rssi = find_prop(param, ESP_BT_GAP_DEV_PROP_RSSI);
    if (cod && rssi) {
        ESP_LOGI(TAG, ESP_BD_ADDR_STR "  %s (class 0x%06" PRIx32 ")  %d dBm",
                 ESP_BD_ADDR_HEX(bda), major_name(*cod), *cod, *rssi);
    }

    uint8_t len = 0;
    uint8_t *eir = find_prop(param, ESP_BT_GAP_DEV_PROP_EIR);
    const uint8_t *name = esp_bt_gap_resolve_eir_data(eir, ESP_BT_EIR_TYPE_CMPL_LOCAL_NAME, &len);
    if (!name) {
        name = esp_bt_gap_resolve_eir_data(eir, ESP_BT_EIR_TYPE_SHORT_LOCAL_NAME, &len);
    }
    if (name) {
        log_name(bda, name, len);
    }

    const char *late_name = find_prop(param, ESP_BT_GAP_DEV_PROP_BDNAME);
    if (late_name) {
        log_name(bda, (const uint8_t *)late_name, strlen(late_name));
    }
}
