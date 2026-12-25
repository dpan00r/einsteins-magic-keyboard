#pragma once

typedef enum {
    LINK_UNUSED, // this firmware does not have the link
    LINK_MISSING,
    LINK_PAIRING,
    LINK_CONNECTED,
    LINK_ERROR,
} link_state_t;

// What releasing the button now would forget.
typedef enum { HOLD_NONE, HOLD_COMPUTER, HOLD_KEYBOARD } hold_t;

// One LED shows both links. A firmware with one link shows that one as if both
// were in the same state. The first match applies:
//   button held 3 s        very fast flicker
//   button held 8 s        off
//   error on either link   three flashes, then a pause
//   pairing on either link fast blink
//   both connected         solid on
//   both missing           slow blink
//   keyboard missing       one flash, then a pause
//   computer missing       two flashes, then a pause
void status_led_start(void);
void status_led_keyboard(link_state_t state);
void status_led_computer(link_state_t state);
void status_led_hold(hold_t hold);
