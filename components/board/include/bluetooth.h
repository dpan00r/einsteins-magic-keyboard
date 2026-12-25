#pragma once

#include "esp_bt.h"

// Starts NVS and the Bluetooth stack. With only one radio mode, the memory of
// the other one is freed. Call once, before kb_host_start and kb_device_start.
void bluetooth_start(esp_bt_mode_t mode);
