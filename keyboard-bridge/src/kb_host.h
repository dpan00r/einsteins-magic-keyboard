#pragma once

#include <stddef.h>
#include <stdint.h>

// Called for every input report. Runs on the Bluetooth task: copy and return.
typedef void (*kb_report_cb_t)(const uint8_t *data, size_t len);

// Called when the keyboard disconnects. Same rules.
typedef void (*kb_lost_cb_t)(void);

// Finds, pairs with and stays connected to the A1644. NVS and Bluedroid must be
// running.
void kb_host_start(kb_report_cb_t on_report, kb_lost_cb_t on_lost);

// Erases the saved keyboard and restarts the board.
void kb_host_forget(void);
