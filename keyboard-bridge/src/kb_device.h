#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

// Standard HID keyboard report: modifiers, reserved, up to six keys.
typedef struct {
    uint8_t modifiers;
    uint8_t reserved;
    uint8_t keys[6];
} kb_report_t;

// Makes the board a Bluetooth keyboard that one computer or phone can pair
// with. NVS and Bluedroid must be running.
void kb_device_start(void);

// Accepts the pairing whose code is being shown. False if there is none.
bool kb_device_confirm_pairing(void);

// Sends the keys currently held. Blocks until the report is handed over.
// Fails unless a paired host is connected over an encrypted link.
esp_err_t kb_device_send(const kb_report_t *report);

// Erases the pairing and restarts the board.
void kb_device_forget(void);
