#include "assistant.h"

#include <stdio.h>
#include <string.h>

#include "fix.h"
#include "keyboard.h"
#include "model.h"
#include "suggest.h"

// The counterpart of makes-sense's qmk/ms_qmk.c, for a keyboard that reports all
// keys held instead of single presses.

#define MOD_SHIFT 0x22      // left and right
#define MOD_LEFT_SHIFT 0x02
#define KEY_A 0x04
#define KEY_Y 0x1C
#define KEY_ENTER 0x28
#define KEY_BACKSPACE 0x2A
#define KEY_TAB 0x2B
#define KEY_SPACE 0x2C
#define KEY_RIGHT 0x4F
#define KEY_LEFT 0x50
#define KEY_KEYPAD_ENTER 0x58

#define MEDIA_GLOBE 0x029D
#define MEDIA_ALL_WINDOWS 0x029F
#define MEDIA_ALL_APPS 0x02A2

#define KEY_SLOTS 6
// The computer repeats a key held longer than this, which the model does not see.
#define HELD_MS 300
#define TIMED_STEPS 64

// What the keys from KEY_A on type on a US layout. Those that type nothing here
// (Enter, Escape, Backspace, Tab and one that US keyboards lack) are 0.
static const char PLAIN[] = "abcdefghijklmnopqrstuvwxyz1234567890\0\0\0\0 -=[]\\\0;'`,./";
static const char SHIFTED[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\0\0\0\0 _+{}|\0:\"~<>?";
#define TYPING_KEYS (sizeof(PLAIN) - 1)
_Static_assert(sizeof(PLAIN) == sizeof(SHIFTED), "one character per key");

// macOS acts on the Globe key when it is pressed and released alone. So it is
// kept back until that is known: Fn + Space must not look like that.
typedef enum { GLOBE_UP, GLOBE_WAITING, GLOBE_USED, GLOBE_SENT } globe_t;

static bool s_ready;
static assistant_send_t s_send;
static assistant_clock_t s_clock;

static kb_report_t s_held;  // what the user holds
static bool s_hidden[256];  // held, but not (or no longer) shown to the computer
static globe_t s_globe;
static kb_report_t s_sent;  // what the computer has
static bool s_failed;       // a report did not arrive, so the text is not known

static uint8_t s_last_key;
static uint32_t s_last_press;
static bool s_last_down;

/* ---------- To the computer ---------- */

static void send(const kb_report_t *report)
{
    if (s_failed) {
        return; // do not type the rest of something that was cut off
    }
    s_failed = !s_send(report);
    s_sent = *report;
    s_sent.reserved = s_failed; // differs from any report, so the next one is sent
}

// Shows the computer what the user holds.
static void sync(void)
{
    kb_report_t report = {.modifiers = s_held.modifiers};
    int count = 0;
    for (int i = 0; i < KEY_SLOTS; i++) {
        uint8_t key = s_held.keys[i];
        if (key && !s_hidden[key]) {
            report.keys[count++] = key;
        }
    }
    count = 0;
    for (int i = 0; i < KB_MEDIA_SLOTS; i++) {
        uint16_t usage = s_held.media[i];
        if (usage && (usage != MEDIA_GLOBE || s_globe == GLOBE_SENT)) {
            report.media[count++] = usage;
        }
    }
    if (memcmp(&report, &s_sent, sizeof(report)) != 0) {
        send(&report);
    }
}

static void press(uint8_t modifiers, uint8_t key)
{
    kb_report_t report = {.modifiers = modifiers, .keys = {key}};
    memcpy(report.media, s_sent.media, sizeof(report.media));
    send(&report);
}

static void tap(uint8_t modifiers, uint8_t key, int count)
{
    for (int i = 0; i < count; i++) {
        press(modifiers, key);
        press(modifiers, 0);
    }
}

// Each report costs a Bluetooth interval, so one letter follows another without
// a release in between, except when it is the same key.
static void type(const char *text)
{
    uint8_t before = 0;
    for (; *text; text++) {
        uint8_t key = 0, modifiers = 0;
        if (*text == '\n') {
            key = KEY_ENTER;
        }
        for (size_t i = 0; i < TYPING_KEYS && !key; i++) {
            if (PLAIN[i] == *text) {
                key = KEY_A + i;
            } else if (SHIFTED[i] == *text) {
                key = KEY_A + i;
                modifiers = MOD_LEFT_SHIFT;
            }
        }
        if (key == before) {
            press(0, 0);
        }
        press(modifiers, key);
        before = key;
    }
    press(0, 0);
}

// Lets go of the user's keys, so that they do not mix with what is typed next.
// Keys stay hidden until released: showing them again would type them twice.
static void let_go(void)
{
    for (int i = 0; i < KEY_SLOTS; i++) {
        s_hidden[s_held.keys[i]] = true;
    }
    if (s_sent.modifiers || s_sent.keys[0]) {
        press(0, 0);
    }
}

// Types what the model asks for.
static void drain(void)
{
    kb_out_t out;
    bool typed = false;
    while (kb_output(&out)) {
        if (!typed) {
            let_go();
            typed = true;
        }
        switch (out.kind) {
        case KB_OUT_TEXT:
            type(out.text);
            break;
        case KB_OUT_SELECT_BACK:
            tap(MOD_LEFT_SHIFT, KEY_LEFT, out.count);
            press(0, 0);
            break;
        case KB_OUT_RIGHT:
            tap(0, KEY_RIGHT, 1);
            break;
        case KB_OUT_BACKSPACE:
            tap(0, KEY_BACKSPACE, out.count);
            break;
        }
    }
    if (typed) {
        sync();
    }
}

/* ---------- Keys ---------- */

static char typed_char(uint8_t key, bool shift)
{
    if (key < KEY_A || key >= KEY_A + TYPING_KEYS) {
        return 0;
    }
    return (shift ? SHIFTED : PLAIN)[key - KEY_A];
}

static bool last_key_repeated(uint32_t now)
{
    return s_last_down && (typed_char(s_last_key, false) || s_last_key == KEY_BACKSPACE)
           && now - s_last_press > HELD_MS;
}

static bool has_media(const kb_report_t *report, uint16_t usage)
{
    for (int i = 0; i < KB_MEDIA_SLOTS; i++) {
        if (report->media[i] == usage) {
            return true;
        }
    }
    return false;
}

static void next_mode(void)
{
    kb_mode_t mode = kb_mode();
    kb_set_mode(mode == KB_GHOST_TEXT ? KB_TAB_ONLY : mode == KB_TAB_ONLY ? KB_OFF : KB_GHOST_TEXT);
}

static void type_status(void)
{
    kb_key_other(s_clock()); // the text on screen is about to change
    drain();
    let_go();
    float next[MS_SYMBOLS];
    ms_truncate(0);
    uint32_t start = s_clock();
    for (int i = 0; i < TIMED_STEPS; i++) {
        ms_step(17 + i % 26, next); // the letters
    }
    uint32_t took = s_clock() - start;
    ms_truncate(0);
    kb_mode_t mode = kb_mode();
    unsigned tenths = (took * 10 + TIMED_STEPS / 2) / TIMED_STEPS;
    char text[32];
    snprintf(text, sizeof(text), "%s, %u.%u ms",
             mode == KB_GHOST_TEXT ? "ghost text" : mode == KB_TAB_ONLY ? "tab-only" : "off",
             tenths / 10, tenths % 10);
    type(text); // the model reads on after the next space
}

// Whether the key is kept from the computer.
static bool take_key(uint8_t key, uint32_t now, bool caps_lock)
{
    bool fn = has_media(&s_held, MEDIA_GLOBE);
    bool shift = s_held.modifiers & MOD_SHIFT;
    bool shortcut = s_held.modifiers & ~MOD_SHIFT;

    if (last_key_repeated(now)) {
        kb_key_other(now);
    }
    s_last_key = key;
    s_last_press = now;
    s_last_down = true;

    if (fn && !shortcut && (key == KEY_SPACE || key == KEY_Y)) {
        if (s_globe == GLOBE_WAITING) {
            s_globe = GLOBE_USED;
        }
        if (key == KEY_SPACE) {
            next_mode();
            drain(); // removes a suggestion shown in the mode before
        } else {
            type_status();
        }
        return true;
    }

    kb_verdict_t verdict;
    char c = typed_char(key, shift);
    if (key == KEY_ENTER || key == KEY_KEYPAD_ENTER) {
        verdict = shortcut ? kb_key_enter_modified(now) : kb_key_enter(now);
    } else if (shortcut || fn || caps_lock) {
        verdict = kb_key_other(now); // or text that the model cannot follow
    } else if (key == KEY_BACKSPACE) {
        verdict = kb_key_backspace(now);
    } else if (key == KEY_TAB && !shift) {
        verdict = kb_key_tab(now);
    } else {
        verdict = c ? kb_key_char(c, now) : kb_key_other(now);
        if (kb_mode() == KB_TAB_ONLY) {
            kb_fix_clear(); // nothing changes without Tab (the original does fix here)
        }
    }
    drain(); // before the key itself
    return verdict == KB_SWALLOW;
}

static void release_keys(const kb_report_t *report, uint32_t now)
{
    for (int i = 0; i < KEY_SLOTS; i++) {
        uint8_t key = s_held.keys[i];
        if (!key || memchr(report->keys, key, KEY_SLOTS)) {
            continue;
        }
        if (key == s_last_key) {
            if (last_key_repeated(now)) {
                kb_key_other(now);
            }
            s_last_down = false;
        }
        s_held.keys[i] = 0;
        s_hidden[key] = false;
    }
}

static void update_globe(bool held)
{
    if (!held) {
        if (s_globe == GLOBE_WAITING) { // pressed alone: show it now
            s_globe = GLOBE_SENT;
            sync();
        }
        s_globe = GLOBE_UP;
    } else if (s_globe == GLOBE_UP) {
        s_globe = GLOBE_WAITING;
    }
}

static void show_globe(void)
{
    if (s_globe == GLOBE_WAITING || s_globe == GLOBE_USED) {
        s_globe = GLOBE_SENT;
        sync();
    }
}

void assistant_report(const kb_report_t *report, uint32_t now, bool caps_lock)
{
    if (!s_ready) {
        s_send(report);
        return;
    }
    if (s_failed) {
        assistant_forget();
    }
    release_keys(report, now);
    update_globe(has_media(report, MEDIA_GLOBE));

    // Volume and similar keys do not touch the text, but these change windows.
    bool leaves = false;
    for (int i = 0; i < KB_MEDIA_SLOTS; i++) {
        uint16_t usage = report->media[i];
        leaves |= (usage == MEDIA_ALL_WINDOWS || usage == MEDIA_ALL_APPS)
                  && !has_media(&s_held, usage);
    }
    uint8_t new_modifiers = report->modifiers & ~s_held.modifiers;
    if (leaves || (new_modifiers & ~MOD_SHIFT)) {
        kb_key_other(now);
        drain();
    }
    s_held.modifiers = report->modifiers;
    memcpy(s_held.media, report->media, sizeof(s_held.media));
    if (new_modifiers) {
        show_globe();
    }

    for (int i = 0; i < KEY_SLOTS; i++) {
        uint8_t key = report->keys[i];
        if (!key || memchr(s_held.keys, key, KEY_SLOTS)) {
            continue;
        }
        bool taken = take_key(key, now, caps_lock);
        if (!taken) {
            show_globe(); // before the key, for shortcuts such as Globe + F
        }
        uint8_t *slot = memchr(s_held.keys, 0, KEY_SLOTS);
        if (slot) {
            *slot = key;
            s_hidden[key] = taken;
        }
        sync();
    }
    sync();
}

/* ---------- Between keys ---------- */

bool assistant_work(void)
{
    if (!s_ready || !kb_enabled()) {
        return false;
    }
    if (s_failed) {
        assistant_forget();
    }
    kb_work(s_clock());
    drain();
    return ms_busy() || kb_fix_busy() || kb_suggest_busy();
}

void assistant_forget(void)
{
    if (!s_ready) {
        return;
    }
    kb_key_other(s_clock());
    // It may want to remove a suggestion, but what is on screen is not known.
    kb_out_t out;
    while (kb_output(&out)) {
    }
    s_failed = false;
}

bool assistant_start(const uint8_t *model, const uint8_t *words, const uint8_t *guard,
                     assistant_send_t send_report, assistant_clock_t clock)
{
    s_send = send_report;
    s_clock = clock;
    s_ready = kb_open(model, words, guard);
    return s_ready;
}
