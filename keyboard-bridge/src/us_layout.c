#include "us_layout.h"

#include <stddef.h>

#include "usages.h"

// From KEY_A on. Those that type nothing here (Enter, Escape, Backspace, Tab and
// one that US keyboards lack) are 0.
static const char PLAIN[] = "abcdefghijklmnopqrstuvwxyz1234567890\0\0\0\0 -=[]\\\0;'`,./";
static const char SHIFTED[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\0\0\0\0 _+{}|\0:\"~<>?";
#define TYPING_KEYS (sizeof(PLAIN) - 1)
_Static_assert(sizeof(PLAIN) == sizeof(SHIFTED), "one character per key");

char us_layout_char(uint8_t key, bool shift)
{
    if (key < KEY_A || key >= KEY_A + TYPING_KEYS) {
        return 0;
    }
    return (shift ? SHIFTED : PLAIN)[key - KEY_A];
}

keystroke_t us_layout_key(char c)
{
    for (size_t i = 0; c && i < TYPING_KEYS; i++) {
        if (PLAIN[i] == c) {
            return (keystroke_t){.key = KEY_A + i};
        }
        if (SHIFTED[i] == c) {
            return (keystroke_t){.modifiers = MOD_LEFT_SHIFT, .key = KEY_A + i};
        }
    }
    return (keystroke_t){0};
}
