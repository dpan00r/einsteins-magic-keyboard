#pragma once

// HID usages that the bridge gives a meaning. KEY_ is the keyboard page, MEDIA_
// the consumer page.
#define KEY_A 0x04
#define KEY_Y 0x1C
#define KEY_ENTER 0x28
#define KEY_BACKSPACE 0x2A
#define KEY_TAB 0x2B
#define KEY_SPACE 0x2C
#define KEY_F1 0x3A
#define KEY_F12 0x45
#define KEY_HOME 0x4A
#define KEY_PAGE_UP 0x4B
#define KEY_FORWARD_DELETE 0x4C
#define KEY_END 0x4D
#define KEY_PAGE_DOWN 0x4E
#define KEY_RIGHT 0x4F
#define KEY_LEFT 0x50
#define KEY_DOWN 0x51
#define KEY_UP 0x52
#define KEY_KEYPAD_ENTER 0x58

#define MEDIA_BRIGHTNESS_UP 0x006F
#define MEDIA_BRIGHTNESS_DOWN 0x0070
#define MEDIA_NEXT_TRACK 0x00B5
#define MEDIA_PREVIOUS_TRACK 0x00B6
#define MEDIA_EJECT 0x00B8
#define MEDIA_PLAY_PAUSE 0x00CD
#define MEDIA_MUTE 0x00E2
#define MEDIA_VOLUME_UP 0x00E9
#define MEDIA_VOLUME_DOWN 0x00EA
#define MEDIA_GLOBE 0x029D       // macOS treats it as Fn, whatever the vendor
#define MEDIA_ALL_WINDOWS 0x029F // Mission Control
#define MEDIA_ALL_APPS 0x02A2    // Launchpad

// Bits of the modifiers byte.
#define MOD_LEFT_SHIFT 0x02
#define MOD_SHIFT 0x22 // left and right
