#pragma once

#include <stdbool.h>

typedef struct {
    int held_ms;   // how long the button is, or was, held; 0 if it is not pressed
    bool released; // it was let go just now
} boot_button_t;

void boot_button_start(void);

// Waits a moment, then reads the BOOT button. Call in a loop, from one task.
boot_button_t boot_button_poll(void);
