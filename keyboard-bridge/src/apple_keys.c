#include "apple_keys.h"

#include <string.h>

// The A1644's key report: ID 1, modifiers, reserved, six keys, then a byte with
// Eject (bit 0) and Fn (bit 1).
#define KEY_REPORT_ID 0x01
#define KEY_REPORT_LEN 10
#define KEY_COUNT 6
#define EXTRA_EJECT 0x01
#define EXTRA_FN 0x02
#define TOO_MANY_KEYS 0x01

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

static void add_media(kb_media_t *media, uint16_t usage)
{
    for (int i = 0; i < KB_MEDIA_SLOTS; i++) {
        if (media->usages[i] == 0) {
            media->usages[i] = usage;
            return;
        }
    }
}

bool apple_keys_translate(const uint8_t *data, size_t len, kb_report_t *report, kb_media_t *media)
{
    // A key keeps the meaning it had when pressed, even if Fn changes while it
    // is held.
    static uint8_t held[KEY_COUNT];
    static bool held_fn[KEY_COUNT];

    if (len < KEY_REPORT_LEN || data[0] != KEY_REPORT_ID || data[3] == TOO_MANY_KEYS) {
        return false;
    }
    const uint8_t *keys = &data[3];
    uint8_t extra = data[KEY_REPORT_LEN - 1];
    bool key_fn[KEY_COUNT];

    *report = (kb_report_t){.modifiers = data[1]};
    *media = (kb_media_t){0};
    if (extra & EXTRA_FN) {
        add_media(media, USAGE_GLOBE);
    }
    if (extra & EXTRA_EJECT) {
        add_media(media, USAGE_EJECT);
    }
    for (int i = 0; i < KEY_COUNT; i++) {
        uint8_t key = keys[i];
        const uint8_t *before = key ? memchr(held, key, KEY_COUNT) : NULL;
        key_fn[i] = before ? held_fn[before - held] : (extra & EXTRA_FN) != 0;
        if (key_fn[i]) {
            report->keys[i] = with_fn(key);
        } else if (key >= USAGE_F1 && key <= USAGE_F12 && TOP_ROW[key - USAGE_F1]) {
            add_media(media, TOP_ROW[key - USAGE_F1]);
        } else {
            report->keys[i] = key;
        }
    }
    memcpy(held, keys, KEY_COUNT);
    memcpy(held_fn, key_fn, sizeof(held_fn));
    return true;
}
