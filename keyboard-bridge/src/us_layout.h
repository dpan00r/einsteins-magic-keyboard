#pragma once

#include <stdbool.h>
#include <stdint.h>

// What keys type on a US layout.

typedef struct {
    uint8_t modifiers;
    uint8_t key;
} keystroke_t;

// The character a key types, or 0. Enter, Backspace, Tab and Escape count as
// typing nothing.
char us_layout_char(uint8_t key, bool shift);

// The key that types a character; key 0 if there is none.
keystroke_t us_layout_key(char c);
