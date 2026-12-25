#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "kb_device.h"

// Types to the computer, and knows which keys the computer sees as held.
//
// Once a report does not arrive, nothing more is sent until typist_resume, so
// that the rest of something that was cut off is not typed.

// Sends a report to the computer. False if it did not arrive.
typedef bool (*typist_send_t)(const kb_report_t *report);

void typist_start(typist_send_t send);

// Makes these the held keys. Sends nothing if the computer has them already.
void typist_show(const kb_report_t *report);

// The functions below leave the media keys as they are.

// Releases all keys and modifiers.
void typist_let_go(void);

// Presses and releases a key `count` times, then lets go of the modifiers.
void typist_tap(uint8_t modifiers, uint8_t key, int count);

// Types text on a US layout, starting with no key held.
void typist_type(const char *text);

bool typist_failed(void);
void typist_resume(void);
