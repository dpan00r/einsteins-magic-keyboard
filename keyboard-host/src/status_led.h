#pragma once

typedef enum {
    LED_SEARCHING, // slow blink
    LED_PAIRING,   // fast blink
    LED_CONNECTED, // solid on
    LED_ERROR,     // two short flashes, then a pause
} led_pattern_t;

void status_led_start(void);
void status_led_set(led_pattern_t pattern);
