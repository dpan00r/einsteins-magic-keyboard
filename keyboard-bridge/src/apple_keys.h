#pragma once

#include "a1644_report.h"
#include "kb_device.h"

// Turns an A1644 report into what a computer expects. The A1644 only reports
// F1 to F12, arrows and so on, plus the state of Fn: giving the top row its
// printed functions is normally the job of macOS, which only does it for
// keyboards with Apple's vendor ID.
// Remembers how each held key was pressed, so it must see every report.
kb_report_t apple_keys_translate(const a1644_report_t *in);
