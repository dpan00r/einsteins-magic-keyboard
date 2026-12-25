#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "kb_device.h"

// Puts the makes-sense model between the keys and the computer: it finishes
// words, fixes typos and holds Enter on a secret or abuse.
//   Tab         accepts a suggestion
//   Fn + Space  ghost text, then Tab-only (no fixes, and suggestions only appear
//               on Tab), then off
//   Fn + Y      types the mode and how long one model step takes
// It assumes a US layout. It has no ESP-IDF calls, so that it can be tested on a
// computer. Call everything from one task.

// Sends a report to the computer. False if it did not arrive.
typedef bool (*assistant_send_t)(const kb_report_t *report);
typedef uint32_t (*assistant_clock_t)(void); // milliseconds

// False if the model cannot be read; reports then pass unchanged.
bool assistant_start(const uint8_t *model, const uint8_t *words, const uint8_t *guard,
                     assistant_send_t send, assistant_clock_t clock);

// Takes the keys now held, from apple_keys_translate, and when they were read.
void assistant_report(const kb_report_t *report, uint32_t now, bool caps_lock);

// One small piece of work between keys. True if there is more to do at once.
bool assistant_work(void);

// Keys were missed: stop suggesting and fixing until the next space.
void assistant_forget(void);
