# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Status

- `blink-test/`: Arduino LED test. Flashed and confirmed working.
- `keyboard-host/`: ESP-IDF firmware that pairs with the A1644 and prints keypresses over USB serial. Tested on the board on 2026-12-25: pairing, forgetting and pairing again, reconnecting after a power cycle, and letter, Shift, Fn, Eject and arrow keys.
- `keyboard-device/`: ESP-IDF firmware that makes the board a Bluetooth keyboard for the laptop, without the A1644. The user confirmed on 2026-12-25 that it works with the Mac. An Android phone was refused because the Mac was already saved (only one device is remembered); pairing the phone on its own is not tested yet.

Goal: Magic Keyboard -> ESP32 -> laptop, both links over Bluetooth, with a small model on the ESP32 that predicts the next key. Order agreed with the user: get `keyboard-device` working alone (Mac first, then phone), then run both links in one firmware, then the prediction. The prediction has open design questions, so ask the user.

## Firmware (`keyboard-host/src`)

- `kb_host.c`: finding, pairing and reconnecting. Reports leave through one callback, which is where later features attach.
- `scan_log.c`: lists every discoverable Bluetooth Classic device during a search, for troubleshooting. It has no effect on pairing.
- `main.c`: prints raw and decoded reports. Holding BOOT for 3 seconds forgets the keyboard.
- Only vendor `0x004C`, product `0x0267` (A1644) is allowed. The ID is read over SDP before pairing. Keep this check: the ESP-IDF HID host accepts incoming connections from any device by default.
- Pairing is refused once a keyboard is saved, so a device copying its address cannot replace it. To pair again, hold BOOT.
- The A1644 pairs without a code. Key reports are 10 bytes with ID `0x01` (layout in `main.c`); report `0x90` appears to carry the battery level.
- The serial output contains everything typed on the A1644. Do not commit or share logs.

## Firmware (`keyboard-device/src`)

- The laptop link uses Bluetooth Low Energy, not Classic: in ESP-IDF the Classic HID host and HID device register the same L2CAP channels, so they cannot run together. BLE also works with phones.
- `kb_device.c`: advertising, pairing and sending reports. `main.c`: BOOT button and test word. The LED code is compiled from `keyboard-host/src`.
- Pairing shows a code on the computer and on serial; a short press on BOOT accepts it. Pairing without a code is refused, and so is any new pairing once a computer is saved.
- Once connected, a short press on BOOT types "hello". Holding it for 3 seconds forgets the computer; remove the keyboard on the computer too.
- Reports are only sent after encryption is confirmed (`s_ready`). `esp_hid` alone does not check this.
- Computers may cache the report descriptor: after changing it, forget and pair again.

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

Run from `keyboard-host/` or `keyboard-device/` (flashing one replaces the other):

```bash
~/.platformio/penv/bin/pio run                      # build
~/.platformio/penv/bin/pio run -t upload            # build and flash
~/.platformio/penv/bin/pio device monitor -b 115200 # serial output
```

The platform is pinned to `espressif32@7.0.1` (ESP-IDF 6.0.1). After changing `sdkconfig.defaults`, delete the generated `sdkconfig.esp32dev`, or the change is ignored.

## Git

Commit finished changes without asking; the user wants this.

This folder is its own repository. The parent folder, `~/Desktop/Coding`, is a separate repository with unrelated staged files; do not commit there.
