// A simulated computer reads the reports that assistant.c sends, like a text field.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assistant.h"
#include "keyboard.h"

#define SHIFT 0x02
#define CMD 0x08
#define ENTER 0x28
#define BACKSPACE 0x2A
#define TAB 0x2B
#define SPACE 0x2C
#define LEFT 0x50
#define GLOBE 0x029D

static const char PLAIN[] = "abcdefghijklmnopqrstuvwxyz1234567890\n\0\0\t -=[]\\\0;'`,./";
static const char SHIFTED[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\n\0\0\t _+{}|\0:\"~<>?";

static char s_text[4096]; // the cursor is always at its end
static int s_length, s_selected, s_reports, s_globe_alone, s_shortcuts;
static kb_report_t s_seen;
static bool s_globe_used, s_offline;
static uint32_t s_now = 1000;
static int s_failures;

static uint32_t clock_ms(void)
{
    return s_now;
}

static bool in(const uint8_t *keys, uint8_t key)
{
    return memchr(keys, key, 6);
}

static bool globe(const kb_report_t *r)
{
    return r->media[0] == GLOBE || r->media[1] == GLOBE;
}

static void key_down(uint8_t modifiers, uint8_t key)
{
    if (modifiers & ~0x22) {
        s_shortcuts++;
    } else if (key == LEFT) {
        s_selected += modifiers & SHIFT ? 1 : 0;
    } else if (key == 0x4F) {
        s_selected = 0;
    } else if (key == BACKSPACE) {
        s_length -= s_selected ? s_selected : s_length > 0;
        s_selected = 0;
    } else if (key >= 4 && key < 4 + sizeof(PLAIN) - 1) {
        s_length -= s_selected;
        s_selected = 0;
        s_text[s_length++] = (modifiers & 0x22 ? SHIFTED : PLAIN)[key - 4];
    }
    s_text[s_length] = 0;
}

static bool receive(const kb_report_t *r)
{
    if (s_offline) {
        return false;
    }
    s_reports++;
    if (globe(r) && !globe(&s_seen)) {
        s_globe_used = false;
    }
    for (int i = 0; i < 6; i++) {
        if (r->keys[i] && !in(s_seen.keys, r->keys[i])) {
            s_globe_used = true;
            key_down(r->modifiers, r->keys[i]);
        }
    }
    if (!globe(r) && globe(&s_seen) && !s_globe_used) {
        s_globe_alone++;
    }
    s_seen = *r;
    return true;
}

static void settle(int ms)
{
    for (int i = 0; i < ms; i++) {
        s_now++;
        while (assistant_work()) {
        }
    }
}

static void report(uint8_t modifiers, const char *keys, bool fn)
{
    kb_report_t r = {.modifiers = modifiers};
    memcpy(r.keys, keys, strlen(keys));
    r.media[0] = fn ? GLOBE : 0;
    assistant_report(&r, s_now, false);
}

static void tap(uint8_t modifiers, uint8_t key)
{
    char keys[2] = {(char)key};
    report(modifiers, keys, false);
    settle(40);
    report(0, "", false);
    settle(40);
}

static void type(const char *text)
{
    for (; *text; text++) {
        for (size_t i = 0; i < sizeof(PLAIN) - 1; i++) {
            if (PLAIN[i] == *text) {
                tap(0, 4 + i);
                break;
            }
            if (SHIFTED[i] == *text) {
                tap(SHIFT, 4 + i);
                break;
            }
        }
    }
}

static void check(bool ok, const char *what)
{
    static const kb_report_t NONE;
    if (memcmp(&s_seen, &NONE, sizeof(NONE)) != 0) {
        printf("FAIL %s: a key stayed down\n", what);
        s_failures++;
    }
    printf("%s %s", ok ? "ok  " : "FAIL", what);
    printf("  [%s] selected %d\n", s_text, s_selected);
    s_failures += !ok;
}

static bool text_is(const char *text, int selected)
{
    return strcmp(s_text, text) == 0 && s_selected == selected;
}

static uint8_t *load(const char *name)
{
    char path[256];
    snprintf(path, sizeof(path), DATA "%s", name);
    FILE *f = fopen(path, "rb");
    uint8_t *data = malloc(1 << 17);
    if (!f || !data || !fread(data, 1, 1 << 17, f)) {
        exit(2);
    }
    fclose(f);
    return data;
}

static uint8_t *s_model, *s_words, *s_guard;

static void start(void)
{
    s_length = s_selected = 0;
    s_text[0] = 0;
    s_offline = false;
    if (!assistant_start(s_model, s_words, s_guard, receive, clock_ms)) {
        printf("FAIL the model cannot be read\n");
        exit(1);
    }
}

static void fn_tap(uint8_t key)
{
    char keys[2] = {(char)key};
    report(0, "", true);
    settle(30);
    report(0, keys, true);
    settle(30);
    report(0, "", true);
    settle(30);
    report(0, "", false);
    settle(30);
}

// Starts again in ghost text, which does the most, so most tests use it.
static void fresh(void)
{
    start();
    fn_tap(SPACE);
}

// Types each line of the input and prints the result, to compare with the original.
static int type_lines(void)
{
    char line[1024];
    while (fgets(line, sizeof(line), stdin)) {
        line[strcspn(line, "\n")] = 0;
        fresh();
        type(line);
        settle(1000);
        printf("%s|%d\n", s_text, s_selected);
    }
    return 0;
}

int main(int argc, char **argv)
{
    (void)argv;
    s_model = load("student.bin");
    s_words = load("words.bin");
    s_guard = load("guard.bin");
    if (argc > 1) {
        return type_lines();
    }

    start();
    type("see you tomo");
    settle(1000);
    check(text_is("see you tomo", 0), "teacher at start suggests nothing");
    type("row i think teh ");
    settle(1000);
    check(text_is("see you tomorow i think the ", 0), // not sure enough of the first
          "teacher fixes a typo");
    type("see you tomo");
    settle(1000);
    int length = s_length;
    tap(0, TAB);
    check(s_length == length + 1 && s_text[length] == '\t', "teacher passes Tab on");

    fresh();
    type("see you tomo");
    int before = s_reports;
    settle(1000);
    check(strncmp(s_text, "see you tomorrow", 16) == 0 && s_selected >= 4, "ghost text");
    printf("     %d reports for %d letters\n", s_reports - before, s_selected);
    int shown = s_length;
    tap(0, TAB);
    check(s_length == shown && s_selected == 0, "Tab keeps it");

    fresh();
    type("see you tomo");
    settle(1000);
    type("x");
    check(text_is("see you tomox", 0), "typing replaces it");

    fresh();
    type("see you tomo");
    settle(1000);
    tap(0, BACKSPACE);
    check(text_is("see you tomo", 0), "Backspace removes it");

    fresh();
    type("i will see you tomorow ");
    settle(100);
    check(strcmp(s_text, "i will see you tomorrow ") == 0, "typo fixed");

    fresh();
    type("i will see you tomorow");
    settle(200);
    report(0, "\x2C", false); // Space, still held while the fix is typed
    settle(200);
    report(0, "\x2C\x04", false);
    settle(20);
    report(0, "\x04", false);
    settle(20);
    report(0, "", false);
    settle(20);
    check(text_is("i will see you tomorrow a", 0), "a key held during a fix");

    fresh();
    report(0, "\x0B", false); // h, then e before h is released, as in fast typing
    report(0, "\x0B\x08", false);
    report(0, "\x08\x0F", false);
    report(0, "\x0F", false);
    report(0, "", false);
    report(0, "\x0F\x12", false); // two keys in one report
    report(0, "", false);
    check(text_is("hello", 0), "overlapping keys");

    fresh();
    type("my password is Xk9#mQ2$vL7p");
    type("\n");
    bool held = !strchr(s_text, '\n');
    type("\n");
    check(held && strchr(s_text, '\n'), "Enter held once on a secret");

    fresh();
    type("ok thanks\n");
    check(text_is("ok thanks\n", 0), "Enter passes otherwise");

    fresh();
    type("see you tomo");
    s_globe_alone = 0;
    fn_tap(SPACE);
    settle(1000);
    check(kb_mode() == KB_TAB_ONLY && text_is("see you tomo", 0) && !s_globe_alone,
          "Fn + Space: Tab-only shows nothing");
    tap(0, TAB);
    check(strncmp(s_text, "see you tomorrow", 16) == 0 && s_selected == 0, "Tab types it");
    fn_tap(SPACE);
    type(" see you tomo");
    settle(1000);
    check(kb_mode() == KB_OFF && s_selected == 0, "off");

    fresh();
    type("see you tomo");
    settle(1000);
    bool suggested = s_selected > 0;
    fn_tap(SPACE);
    fn_tap(SPACE);
    fn_tap(SPACE);
    type("rrow i think teh ");
    settle(1000);
    check(suggested && text_is("see you tomorrow i think the ", 0),
          "back to teacher from a suggestion shown");

    // Switched at every moment while a suggestion is worked out.
    bool silent = true;
    for (int steps = 0; steps < 400; steps++) {
        fresh();
        type("see you tomo");
        settle(260);
        s_now += 100;
        for (int i = 0; i < steps; i++) {
            assistant_work();
        }
        fn_tap(SPACE);
        fn_tap(SPACE);
        fn_tap(SPACE);
        settle(1000);
        silent &= text_is("see you tomo", 0);
    }
    check(silent, "teacher stops a suggestion being worked out");

    fresh();
    fn_tap(SPACE);
    type("i think teh ");
    settle(1000);
    check(text_is("i think teh ", 0), "Tab-only leaves a typo");
    fn_tap(SPACE);
    fn_tap(SPACE);
    fn_tap(SPACE);
    type("i think teh ");
    settle(200);
    check(strncmp(s_text, "i think teh i think the ", 24) == 0, "ghost text fixes it again");

    fresh();
    s_globe_alone = 0;
    report(0, "", true);
    settle(50);
    report(0, "", false);
    check(s_globe_alone == 1, "Fn alone is still the Globe key");

    fresh();
    s_shortcuts = 0;
    report(CMD, "", false);
    report(CMD, "\x06", false);
    report(CMD, "", false);
    report(0, "", false);
    check(s_shortcuts == 1 && text_is("", 0), "Cmd + C");

    start();
    fn_tap(0x1C);
    fn_tap(SPACE);
    fn_tap(0x1C);
    fn_tap(SPACE);
    fn_tap(0x1C);
    fn_tap(SPACE);
    fn_tap(0x1C);
    check(text_is("teacher, 0.0 msghost text, 0.0 mstab-only, 0.0 msoff, 0.0 ms", 0), "Fn + Y");
    fn_tap(SPACE);
    fn_tap(SPACE);
    type(" see you tomo");
    settle(1000);
    check(s_selected >= 4, "ghost text after Fn + Y");

    fresh();
    type("see you tomo");
    s_offline = true;
    settle(1000);
    s_offline = false;
    type("r");
    assistant_forget();
    settle(1000);
    check(text_is("see you tomor", 0), "a lost connection");

    fresh();
    static const uint8_t NOT_A_MODEL[4096];
    bool opened = assistant_start(NOT_A_MODEL, s_words, s_guard, receive, clock_ms);
    type("a");
    s_offline = true;
    type("b");
    s_offline = false;
    type("c");
    check(!opened && text_is("ac", 0), "without a model, keys pass, also after a lost report");

    // Random keys, up to four held: nothing may stay down or crash.
    fresh();
    srand(1);
    for (int i = 0; i < 30000; i++) {
        static kb_report_t r;
        int slot = rand() % 4;
        uint8_t key = rand() % 3 ? 4 + rand() % 55 : 0;
        if (!key || !in(r.keys, key)) {
            r.keys[slot] = key;
        }
        r.modifiers = rand() % 8 ? 0 : 1 << rand() % 8;
        r.media[0] = rand() % 10 ? 0 : GLOBE;
        s_offline = rand() % 200 == 0;
        assistant_report(&r, s_now, rand() % 50 == 0);
        settle(rand() % 40 ? rand() % 20 : 500);
        if (s_length > 3000) {
            s_length = s_selected = 0;
        }
        if (s_selected > s_length) {
            s_selected = s_length;
        }
    }
    s_offline = false;
    report(0, "", false);
    settle(1);
    report(0, "", false);
    s_text[0] = 0;
    check(true, "random keys");

    printf("%d failed\n", s_failures);
    return s_failures != 0;
}
