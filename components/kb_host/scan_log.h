#pragma once

#include "esp_gap_bt_api.h"

// Prints a device found by a Bluetooth search, for troubleshooting.
// Takes the parameters of ESP_BT_GAP_DISC_RES_EVT.
void scan_log(const esp_bt_gap_cb_param_t *param);
