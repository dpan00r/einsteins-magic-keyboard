#pragma once

#include <stddef.h>
#include <stdint.h>

#define A1644_KEY_REPORT_ID 0x01
#define A1644_KEY_COUNT 6
#define A1644_EJECT 0x01
#define A1644_FN 0x02

// The key report of the A1644, as it arrives. It lists all keys held.
typedef struct {
    uint8_t id;
    uint8_t modifiers;
    uint8_t reserved;
    uint8_t keys[A1644_KEY_COUNT];
    uint8_t extra; // A1644_EJECT and A1644_FN
} a1644_report_t;

_Static_assert(sizeof(a1644_report_t) == 10, "must match the report on the wire");

// NULL if this is another report, or if too many keys are held: the report then
// has the value 1 in place of every key.
static inline const a1644_report_t *a1644_key_report(const uint8_t *data, size_t len)
{
    const a1644_report_t *report = (const a1644_report_t *)data;
    if (len < sizeof(*report) || report->id != A1644_KEY_REPORT_ID || report->keys[0] == 0x01) {
        return NULL;
    }
    return report;
}
