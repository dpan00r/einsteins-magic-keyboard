# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Status

- `blink-test/`: Arduino LED test. Flashed and confirmed working.
- `keyboard-host/`: ESP-IDF firmware that pairs with the A1644 and prints keypresses over USB serial. It builds, but has not been tested on the board (as of 2026-12-25).

Goal: Magic Keyboard -> ESP32 -> laptop, both links over Bluetooth, with a small model on the ESP32 that predicts the next key. Current step: only print keypresses over USB serial. The laptop link and the prediction are later steps with open design questions; ask the user.

## Firmware (`keyboard-host/src`)

- `kb_host.c`: finding, pairing and reconnecting. Reports leave through one callback, which is where later features attach.
- `main.c`: prints raw and decoded reports. Holding BOOT for 3 seconds forgets the keyboard.
- Only vendor `0x004C`, product `0x0267` (A1644) is allowed. The ID is read over SDP before pairing. Keep this check: the ESP-IDF HID host accepts incoming connections from any device by default.
- The A1644's Bluetooth report layout (Fn and Eject bits) is assumed, not confirmed.

## Hardware

- **Board:** ELEGOO ESP32 dev board, ESP32-D0WD-V3 (rev 3.1), 4 MB flash, CP2102 USB serial at `/dev/cu.usbserial-0001`.
- **Target keyboard:** Magic Keyboard A1644 (2015, Lightning), Bluetooth Classic HID.
- **Do not pair with:** the A3203 Magic Keyboard (vendor `0x004C`, product `0x0320`), which the user types on. Firmware must reject it.
- Plugging the A1644 directly into the Mac by cable can pair it with the Mac.
- **LED:** the user chose the built-in LED over an external RGB LED. GPIO 2, confirmed with `blink-test`.

| LED pattern | Meaning |
|---|---|
| Slow blink | Searching |
| Fast blink | Pairing, or waiting for a code to be typed |
| Solid on | Connected |
| Two short flashes, then a pause | Error |

## Toolchain

PlatformIO is installed but not on `PATH`: use `~/.platformio/penv/bin/pio`. `esptool` runs through `uvx esptool`.

Use the ESP-IDF framework for the keyboard host, not Arduino: the installed prebuilt Arduino libraries enable Bluetooth Classic but not `CONFIG_BT_HID_HOST_ENABLED`, and their sdkconfig is fixed at build time.

```bash
# Identify the chip and flash (restarts the board, writes nothing)
uvx esptool --port /dev/cu.usbserial-0001 flash-id
```

Run from `keyboard-host/`:

```bash
~/.platformio/penv/bin/pio run                      # build
~/.platformio/penv/bin/pio run -t upload            # build and flash
~/.platformio/penv/bin/pio device monitor -b 115200 # serial output
```

Get the user's approval before uploading `keyboard-host` for the first time.

The platform is pinned to `espressif32@7.0.1` (ESP-IDF 6.0.1). After changing `sdkconfig.defaults`, delete the generated `sdkconfig.esp32dev`, or the change is ignored.

## Git

This folder is its own repository. The parent folder, `~/Desktop/Coding`, is a separate repository with unrelated staged files; do not commit there.
