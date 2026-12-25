#include "assistant.h"

#include <stdio.h>
#include <string.h>

#include "fix.h"
#include "keyboard.h"
#include "model.h"
#include "suggest.h"
#include "symbols.h"
#include "typist.h"
#include "us_layout.h"
#include "usages.h"

// The counterpart of makes-sense's qmk/ms_qmk.c, for a keyboard that reports all
// keys held instead of single presses.

#define KEY_SLOTS 6
// The computer repeats a key held longer than this, which the model does not see.
#define HELD_MS 300
#define TIMED_STEPS 64

// macOS acts on the Globe key when it is pressed and released alone. So it is
// kept back until that is known: Fn + Space must not look like that.
typedef enum { GLOBE_UP, GLOBE_WAITING, GLOBE_USED, GLOBE_SENT } globe_t;

static bool s_ready;
static assistant_clock_t s_clock;

static kb_report_t s_held;  // what the user holds
static bool s_hidden[256];  // held, but not (or no longer) shown to the computer
static globe_t s_globe;

static uint8_t s_last_key;
static uint32_t s_last_press;
static bool s_last_down;

/* ---------- To the computer ---------- */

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
    typist_show(&report);
}

// Lets go of the user's keys, so that they do not mix with what is typed next.
// Keys stay hidden until released: showing them again would type them twice.
static void let_go(void)
{
    for (int i = 0; i < KEY_SLOTS; i++) {
        s_hidden[s_held.keys[i]] = true;
    }
    typist_let_go();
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
            typist_type(out.text);
            break;
        case KB_OUT_SELECT_BACK:
            typist_tap(MOD_LEFT_SHIFT, KEY_LEFT, out.count);
            break;
        case KB_OUT_RIGHT:
            typist_tap(0, KEY_RIGHT, 1);
            break;
        case KB_OUT_BACKSPACE:
            typist_tap(0, KEY_BACKSPACE, out.count);
            break;
        }
    }
    if (typed) {
        sync();
    }
}

/* ---------- Keys ---------- */

static bool last_key_repeated(uint32_t now)
{
    return s_last_down && (us_layout_char(s_last_key, false) || s_last_key == KEY_BACKSPACE)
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

// In the order that Fn + Space goes through them. The first is the one at start; its
// kb_mode_t must be the one that kb_open sets.
// Teacher is not in the original: ghost text that never suggests, so only its
// fixes are left. Tab-only does fix in the original; here nothing changes without Tab.
static const struct {
    kb_mode_t mode;
    bool suggests;
    bool fixes;
    const char *name;
} MODES[] = {
    {KB_GHOST_TEXT, false, true, "teacher"},
    {KB_GHOST_TEXT, true, true, "ghost text"},
    {KB_TAB_ONLY, true, false, "tab-only"},
    {KB_OFF, false, false, "off"},
};
#define MODE_COUNT (sizeof(MODES) / sizeof(MODES[0]))

static size_t s_mode; // in MODES

static void next_mode(void)
{
    s_mode = (s_mode + 1) % MODE_COUNT;
    kb_set_mode(MODES[s_mode].mode);
    if (!MODES[s_mode].suggests) {
        // kb_set_mode does neither when its own mode stays the same.
        kb_suggest_stop();
        kb_suggest_withdraw();
    }
    drain(); // removes a suggestion shown in the mode before
}

// The average time of a model step, in tenths of a millisecond. The model must
// not be holding any text.
static unsigned time_model(void)
{
    float next[MS_SYMBOLS];
    ms_truncate(0);
    uint32_t start = s_clock();
    for (int i = 0; i < TIMED_STEPS; i++) {
        ms_step(KB_FIRST_LETTER + i % 26, next);
    }
    uint32_t took = s_clock() - start;
    ms_truncate(0);
    return (took * 10 + TIMED_STEPS / 2) / TIMED_STEPS;
}

static void type_status(void)
{
    kb_key_other(s_clock()); // the text on screen is about to change
    drain();
    let_go();
    unsigned tenths = time_model();
    char text[32];
    snprintf(text, sizeof(text), "%s, %u.%u ms", MODES[s_mode].name, tenths / 10, tenths % 10);
    typist_type(text); // the model reads on after the next space
}

// Tells the model about a key. Returns whether the key is kept from the computer.
static bool model_takes(uint8_t key, uint32_t now, bool fn, bool caps_lock)
{
    bool shift = s_held.modifiers & MOD_SHIFT;
    bool shortcut = s_held.modifiers & ~MOD_SHIFT;
    char c = us_layout_char(key, shift);

    kb_verdict_t verdict;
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
        if (!MODES[s_mode].fixes) {
            kb_fix_clear();
        }
    }
    drain(); // before the key itself
    return verdict == KB_SWALLOW;
}

// Whether the key is kept from the computer.
static bool take_key(uint8_t key, uint32_t now, bool caps_lock)
{
    if (last_key_repeated(now)) {
        kb_key_other(now);
    }
    s_last_key = key;
    s_last_press = now;
    s_last_down = true;

    bool fn = has_media(&s_held, MEDIA_GLOBE);
    bool command = fn && !(s_held.modifiers & ~MOD_SHIFT) && (key == KEY_SPACE || key == KEY_Y);
    if (!command) {
        return model_takes(key, now, fn, caps_lock);
    }
    if (s_globe == GLOBE_WAITING) {
        s_globe = GLOBE_USED;
    }
    if (key == KEY_SPACE) {
        next_mode();
    } else {
        type_status();
    }
    return true;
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

static bool newly_held(const kb_report_t *report, uint16_t usage)
{
    return has_media(report, usage) && !has_media(&s_held, usage);
}

void assistant_report(const kb_report_t *report, uint32_t now, bool caps_lock)
{
    if (!s_ready) {
        typist_resume(); // no text to protect: always try the next report
        typist_show(report);
        return;
    }
    if (typist_failed()) {
        assistant_forget();
    }
    release_keys(report, now);
    update_globe(has_media(report, MEDIA_GLOBE));

    // Volume and similar keys do not touch the text, but these change windows.
    bool leaves = newly_held(report, MEDIA_ALL_WINDOWS) || newly_held(report, MEDIA_ALL_APPS);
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
    if (typist_failed()) {
        assistant_forget();
    }
    if (!MODES[s_mode].suggests) {
        kb_suggest_hush(); // every key allows a suggestion again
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
    typist_resume();
}

bool assistant_start(const uint8_t *model, const uint8_t *words, const uint8_t *guard,
                     typist_send_t send, assistant_clock_t clock)
{
    typist_start(send);
    s_clock = clock;
    s_mode = 0;
    s_ready = kb_open(model, words, guard);
    return s_ready;
}
