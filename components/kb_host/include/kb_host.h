#pragma once

#include <stddef.h>
#include <stdint.h>

// Called for every input report. Runs on the Bluetooth task: copy and return.
// When the keyboard disconnects, a key report without any keys follows, so that
// no key stays down.
typedef void (*kb_report_cb_t)(const uint8_t *data, size_t len);

// Finds, pairs with and stays connected to the A1644. Call
// bluetooth_start first.
void kb_host_start(kb_report_cb_t on_report);

// Erases the saved keyboard and restarts the board.
void kb_host_forget(void);
