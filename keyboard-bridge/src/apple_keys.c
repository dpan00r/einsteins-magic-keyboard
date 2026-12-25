#include "apple_keys.h"

#include <stdbool.h>
#include <string.h>

#include "usages.h"

// Printed functions of the top row, sent unless Fn is held. F5 and F6 have none.
static const uint16_t TOP_ROW[] = {
    MEDIA_BRIGHTNESS_DOWN, // F1
    MEDIA_BRIGHTNESS_UP, // F2
    MEDIA_ALL_WINDOWS, // F3
    MEDIA_ALL_APPS, // F4
    0, // F5
    0, // F6
    MEDIA_PREVIOUS_TRACK, // F7
    MEDIA_PLAY_PAUSE, // F8
    MEDIA_NEXT_TRACK, // F9
    MEDIA_MUTE, // F10
    MEDIA_VOLUME_DOWN, // F11
    MEDIA_VOLUME_UP, // F12
};

static uint8_t with_fn(uint8_t key)
{
    switch (key) {
    case KEY_ENTER:     return KEY_KEYPAD_ENTER;
    case KEY_BACKSPACE: return KEY_FORWARD_DELETE;
    case KEY_RIGHT:     return KEY_END;
    case KEY_LEFT:      return KEY_HOME;
    case KEY_DOWN:      return KEY_PAGE_DOWN;
    case KEY_UP:        return KEY_PAGE_UP;
    default:            return key;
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
        add_media(&out, MEDIA_GLOBE);
    }
    if (in->extra & A1644_EJECT) {
        add_media(&out, MEDIA_EJECT);
    }
    for (int i = 0; i < A1644_KEY_COUNT; i++) {
        uint8_t key = in->keys[i];
        if (!memchr(held, key, sizeof(held))) {
            pressed_with_fn[key] = fn;
        }
        if (pressed_with_fn[key]) {
            out.keys[i] = with_fn(key);
        } else if (key >= KEY_F1 && key <= KEY_F12 && TOP_ROW[key - KEY_F1]) {
            add_media(&out, TOP_ROW[key - KEY_F1]);
        } else {
            out.keys[i] = key;
        }
    }
    memcpy(held, in->keys, sizeof(held));
    return out;
}
