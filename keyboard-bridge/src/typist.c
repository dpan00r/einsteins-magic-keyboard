#include "typist.h"

#include <string.h>

#include "us_layout.h"

static typist_send_t s_send;
static kb_report_t s_sent; // the last report handed over
static bool s_unsure;      // it did not arrive, so what the computer has is not known
static bool s_failed;      // and nobody has called typist_resume since

static void send(const kb_report_t *report)
{
    if (s_failed) {
        return;
    }
    s_sent = *report;
    s_failed = s_unsure = !s_send(report);
}

static void press(uint8_t modifiers, uint8_t key)
{
    kb_report_t report = {.modifiers = modifiers, .keys = {key}};
    memcpy(report.media, s_sent.media, sizeof(report.media));
    send(&report);
}

void typist_show(const kb_report_t *report)
{
    if (s_unsure || memcmp(report, &s_sent, sizeof(*report)) != 0) {
        send(report);
    }
}

void typist_let_go(void)
{
    if (s_sent.modifiers || s_sent.keys[0]) {
        press(0, 0);
    }
}

void typist_tap(uint8_t modifiers, uint8_t key, int count)
{
    for (int i = 0; i < count; i++) {
        press(modifiers, key);
        press(modifiers, 0);
    }
    typist_let_go();
}

// Each report costs a Bluetooth interval, so one letter follows another without
// a release in between, except when it is the same key.
void typist_type(const char *text)
{
    uint8_t before = 0;
    for (; *text; text++) {
        keystroke_t stroke = us_layout_key(*text);
        if (stroke.key == before) {
            press(0, 0);
        }
        press(stroke.modifiers, stroke.key);
        before = stroke.key;
    }
    press(0, 0);
}

bool typist_failed(void)
{
    return s_failed;
}

void typist_resume(void)
{
    s_failed = false;
}

void typist_start(typist_send_t send_report)
{
    s_send = send_report;
}
