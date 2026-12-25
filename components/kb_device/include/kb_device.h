#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#define KB_MEDIA_SLOTS 4

// All keys held. It goes out as two HID reports: a standard keyboard report
// (modifiers, reserved, keys) and one with the media and system keys, which are
// usages of the HID consumer page. 0 is an unused slot.
typedef struct {
    uint8_t modifiers;
    uint8_t reserved;
    uint8_t keys[6];
    uint16_t media[KB_MEDIA_SLOTS];
} kb_report_t;

// Makes the board a Bluetooth keyboard that one computer or phone can pair
// with. Call bluetooth_start first.
void kb_device_start(void);

// Accepts the pairing whose code is being shown. False if there is none.
bool kb_device_confirm_pairing(void);

// Sends the keys currently held. Blocks until they are handed over.
// Fails unless a paired host is connected over an encrypted link.
// Call from one task only.
esp_err_t kb_device_send(const kb_report_t *report);

// Whether Caps Lock is on, as the computer last said.
bool kb_device_caps_lock(void);

// Erases the pairing and restarts the board.
void kb_device_forget(void);
