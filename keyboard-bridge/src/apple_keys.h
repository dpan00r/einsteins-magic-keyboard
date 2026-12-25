#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "kb_device.h"

// Turns an A1644 report into what a computer expects. The A1644 only reports
// F1 to F12, arrows and so on, plus the state of Fn: giving the top row its
// printed functions is normally the job of macOS, which only does it for
// keyboards with Apple's vendor ID.
// False if the report does not describe the keys held.
bool apple_keys_translate(const uint8_t *data, size_t len, kb_report_t *report, kb_media_t *media);
