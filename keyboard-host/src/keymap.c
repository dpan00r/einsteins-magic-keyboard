#include "keymap.h"

#include <stddef.h>

static const char *const NAMES[] = {
    [0x04] = "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m",
    "n", "o", "p", "q", "r", "s", "t", "u", "v", "w", "x", "y", "z",
    [0x1E] = "1", "2", "3", "4", "5", "6", "7", "8", "9", "0",
    [0x28] = "Return", "Escape", "Backspace", "Tab", "Space",
    "-", "=", "[", "]", "\\", "ISO-#", ";", "'", "`", ",", ".", "/", "CapsLock",
    [0x3A] = "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
    [0x49] = "Insert", "Home", "PageUp", "Delete", "End", "PageDown",
    "Right", "Left", "Down", "Up",
    [0x64] = "ISO-\\",
    [0x68] = "F13", "F14", "F15", "F16", "F17", "F18", "F19",
    [0xE0] = "LeftCtrl", "LeftShift", "LeftOption", "LeftCommand",
    "RightCtrl", "RightShift", "RightOption", "RightCommand",
};

const char *key_name(uint8_t usage)
{
    return usage < sizeof(NAMES) / sizeof(NAMES[0]) ? NAMES[usage] : NULL;
}
