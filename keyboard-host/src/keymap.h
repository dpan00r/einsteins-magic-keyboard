#pragma once

#include <stdint.h>

// US-layout name of a USB HID keyboard usage, or NULL if unknown.
const char *key_name(uint8_t usage);
