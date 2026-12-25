#include "apple_keys.h"

#include <stdbool.h>
#include <string.h>

#define USAGE_F1 0x3A
#define USAGE_F12 0x45

// Printed functions of the top row, sent unless Fn is held. F5 and F6 have none.
static const uint16_t TOP_ROW[] = {
    0x0070, // F1: brightness down
    0x006F, // F2: brightness up
    0x029F, // F3: show all windows (Mission Control)
    0x02A2, // F4: show all applications (Launchpad)
    0,
    0,
    0x00B6, // F7: previous track
    0x00CD, // F8: play/pause
    0x00B5, // F9: next track
    0x00E2, // F10: mute
    0x00EA, // F11: volume down
    0x00E9, // F12: volume up
};
#define USAGE_EJECT 0x00B8
#define USAGE_GLOBE 0x029D // macOS treats it as Fn, whatever the vendor

static uint8_t with_fn(uint8_t key)
{
    switch (key) {
    case 0x28: return 0x58; // Return: keypad Enter
    case 0x2A: return 0x4C; // Backspace: forward delete
    case 0x4F: return 0x4D; // Right: End
    case 0x50: return 0x4A; // Left: Home
    case 0x51: return 0x4E; // Down: Page Down
    case 0x52: return 0x4B; // Up: Page Up
    default:   return key;
    }
}

// There are enough slots for Fn, Eject and two top row keys; more are ignored.
static void add_media(kb_report_t *out, uint16_t usage)
{
    for (int i = 0; i < KB_MEDIA_SLOTS; i++) {
        if (out->media[i] == 0) {
            out->media[i] = usage;
            return;
        }
    }
}

kb_report_t apple_keys_translate(const a1644_report_t *in)
{
    // A key keeps the meaning it had when pressed, even if Fn changes while it
    // is held.
    static uint8_t held[A1644_KEY_COUNT];
    static bool pressed_with_fn[256];

    kb_report_t out = {.modifiers = in->modifiers};
    bool fn = in->extra & A1644_FN;
    if (fn) {
        add_media(&out, USAGE_GLOBE);
    }
    if (in->extra & A1644_EJECT) {
        add_media(&out, USAGE_EJECT);
    }
    for (int i = 0; i < A1644_KEY_COUNT; i++) {
        uint8_t key = in->keys[i];
        if (!memchr(held, key, sizeof(held))) {
            pressed_with_fn[key] = fn;
        }
        if (pressed_with_fn[key]) {
            out.keys[i] = with_fn(key);
        } else if (key >= USAGE_F1 && key <= USAGE_F12 && TOP_ROW[key - USAGE_F1]) {
            add_media(&out, TOP_ROW[key - USAGE_F1]);
        } else {
            out.keys[i] = key;
        }
    }
    memcpy(held, in->keys, sizeof(held));
    return out;
}
