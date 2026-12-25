# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Status

- `blink-test/`: Arduino LED test. Flashed and confirmed working.
- `keyboard-host/`: ESP-IDF firmware that pairs with the A1644 and prints keypresses over USB serial. Tested on the board on 2026-12-25: pairing, forgetting and pairing again, reconnecting after a power cycle, and letter, Shift, Fn, Eject and arrow keys.
- `keyboard-device/`: ESP-IDF firmware that makes the board a Bluetooth keyboard for the laptop, without the A1644. The user confirmed on 2026-12-25 that it works with the Mac and with an Android phone, one at a time (only one device is remembered).
- `keyboard-bridge/`: ESP-IDF firmware that runs both links and passes keys through. On 2026-12-25 it was flashed and reconnected to the saved A1644 with both radios on. Typing through to the Mac works, but the user reported a long delay; see "Typing delay" below for the cause and the fix.

Goal: Magic Keyboard -> ESP32 -> laptop, both links over Bluetooth, with a small model on the ESP32 that predicts the next key. Order agreed with the user: `keyboard-device` alone (done), then both links in one firmware (`keyboard-bridge`, in testing), then the prediction. The prediction has open design questions, so ask the user.

## Shared code (`components/`)

- `board` (NVS, Bluetooth start, LED), `kb_host` (link to the A1644) and `kb_device` (link to the computer) are used by all three firmwares, each of which only has its own `main.c`. A change here affects every firmware that uses it: build them all. After the move to `components/` on 2026-12-25, only `keyboard-bridge` was run on the board; the other two were only built.
- Each firmware lists its components in its top `CMakeLists.txt` with `list(APPEND EXTRA_COMPONENT_DIRS ...)`. `set` would remove PlatformIO's own entries.

## Firmware (`keyboard-host/src`)

- `kb_host.c`: finding, pairing and reconnecting. Reports leave through one callback, which is where later features attach.
- `scan_log.c`: lists every discoverable Bluetooth Classic device during a search, for troubleshooting. It has no effect on pairing.
- `main.c`: prints raw and decoded reports. Holding BOOT for 3 seconds forgets the keyboard.
- Only vendor `0x004C`, product `0x0267` (A1644) is allowed. The ID is read over SDP before pairing. Keep this check: the ESP-IDF HID host accepts incoming connections from any device by default.
- Pairing is refused once a keyboard is saved, so a device copying its address cannot replace it. To pair again, hold BOOT.
- The A1644 pairs without a code. Key reports are 10 bytes with ID `0x01` (layout in `components/kb_host/include/a1644_report.h`); report `0x90` appears to carry the battery level.
- The serial output contains everything typed on the A1644. Do not commit or share logs.

## Firmware (`keyboard-device/src`)

- The laptop link uses Bluetooth Low Energy, not Classic: in ESP-IDF the Classic HID host and HID device register the same L2CAP channels, so they cannot run together. BLE also works with phones.
- `kb_device.c`: advertising, pairing and sending reports. `main.c`: BOOT button and test word.
- Pairing shows a code on the computer and on serial; a short press on BOOT accepts it. Pairing without a code is refused, and so is any new pairing once a computer is saved.
- Once connected, a short press on BOOT types "hello". Holding it for 3 seconds forgets the computer; remove the keyboard on the computer too.
- Reports are only sent after encryption is confirmed (`s_ready`). `esp_hid` alone does not check this.
- Computers may cache the report descriptor: after changing it, forget and pair again.

## Firmware (`keyboard-bridge/src`)

- `main.c` forwards reports and handles BOOT; `apple_keys.c` gives Fn, Eject and the top row their meaning; the rest is in `components/`.
- The A1644 only reports F1 to F12 and the state of Fn. macOS translates these itself only for keyboards with Apple's vendor ID, so `apple_keys.c` does it: top row = printed functions, Fn + top row = F1 to F12, Fn + arrows/Backspace/Return = Home/End/Page Up/Page Down/forward delete/Enter. F5 and F6 have no printed function. The macOS setting "Use F1, F2, etc. keys as standard function keys" is not expected to have an effect.
- Fn is sent as the Globe key (consumer usage `0x29D`), because Apple's open-source driver ignores Apple's own Fn usage from other vendors. Media keys, Eject and Globe share report 2.
- Added on 2026-12-25, and the user confirmed that the keys work after pairing the Mac again.
- Every report lists all held keys. If the queue fills, the oldest report is dropped so that the final release always arrives. Losing the A1644 sends "all keys released".
- `esp_hidd_dev_input_set` waits without a time limit and hangs if the computer disconnects at that moment; `gatts_cb` in `kb_device.c` ends the wait.
- Never log which keys were pressed; the log only has counts, delays and free RAM.
- BOOT: short press accepts a pairing code; hold 3 seconds and let go to forget the computer, 8 seconds for the A1644.
- Typing delay, measured on 2026-12-25 with both links up: the Mac sets a 15 ms interval with latency 22, and the ESP32 then took 313 ms on average until a report was acknowledged. `kb_device.c` asks for 15 ms and latency 0 again whenever the computer changes it, up to five times per connection: 27 ms on average. The Mac refused 11.25 ms.
- `kb_host.c` gives a saved keyboard 10 seconds to call before calling it. When both call at once, ESP-IDF 6.0.1 stays in its connecting state and ignores later calls (handle 255 in the log). To test, hold the board in reset for 5 to 15 seconds.
- Open problem, not fixed, reproduced on 2026-12-25 by resetting the board while the A1644 stayed on: all 11 resets that started with a saved pairing failed, and all 13 that started without one paired again. So every second reset fails.
  - What happens: the ESP32 loads the saved key and sends it, the A1644 behaves as if it has no key, and a new pairing starts at once. `may_pair` refuses it, authentication fails (reason 5), and `btc_dm_auth_cmpl_evt` in ESP-IDF deletes the saved key. The next restart then pairs from scratch. The refusal is therefore a consequence; why the A1644 has no key is not known.
  - Tried without success: asking for general or dedicated bonding (ESP-IDF announces "no bonding", the A1644 dedicated bonding), staying connected for 60 seconds, holding the board in reset for 8 or 15 seconds, and a clean HID disconnect before connecting again.
  - Not tried: switching the A1644 off and on while a pairing is saved, so that it calls the board (needs the user); starting the pairing as dedicated bonding with `BTA_DmBond` instead of through the HID connection.
  - Side effect: once the key is deleted, the next restart pairs with any device that reports the A1644's ID, so the protection against a copied address does not survive this failure.
- PlatformIO does not notice changes to `components/*/CMakeLists.txt`: `touch` the `CMakeLists.txt` of the firmware, or the change is ignored.
- The A1644 chooses a 15 ms sniff interval itself, so Bluedroid's sniff settings have no effect.
- The 36 KB model from https://github.com/narasim-teja/makes-sense, timed on this board with both links up: 3.2 ms a step from flash, 2.3 ms with the weights in RAM (9.9 and 7.3 ms before the speed settings in `sdkconfig.defaults`). Running it on core 1 did not slow the reports. It is not part of the bridge yet.

## Hardware

- **Board:** ELEGOO ESP32 dev board, ESP32-D0WD-V3 (rev 3.1), 4 MB flash, CP2102 USB serial at `/dev/cu.usbserial-0001`.
- **Target keyboard:** Magic Keyboard A1644 (2015, Lightning), Bluetooth Classic HID.
- **Do not pair with:** the A3203 Magic Keyboard (vendor `0x004C`, product `0x0320`), which the user types on. Firmware must reject it.
- Plugging the A1644 directly into the Mac by cable can pair it with the Mac.
- **LED:** the user chose the built-in LED over an external RGB LED. GPIO 2, confirmed with `blink-test`.

LED in `keyboard-host` and `keyboard-device` (the patterns for `keyboard-bridge` are in `components/board/include/status_led.h`):

| LED pattern | Meaning |
|---|---|
| Slow blink | Searching |
| Fast blink | Pairing, or waiting for a code to be typed |
| Solid on | Connected |
| Three short flashes, then a pause | Error |

## Toolchain

PlatformIO is installed but not on `PATH`: use `~/.platformio/penv/bin/pio`. `esptool` runs through `uvx esptool`.

Use the ESP-IDF framework for the keyboard host, not Arduino: the installed prebuilt Arduino libraries enable Bluetooth Classic but not `CONFIG_BT_HID_HOST_ENABLED`, and their sdkconfig is fixed at build time.

```bash
# Identify the chip and flash (restarts the board, writes nothing)
uvx esptool --port /dev/cu.usbserial-0001 flash-id
```

Run from `keyboard-host/`, `keyboard-device/` or `keyboard-bridge/` (flashing one replaces the other):

```bash
~/.platformio/penv/bin/pio run                      # build
~/.platformio/penv/bin/pio run -t upload            # build and flash
~/.platformio/penv/bin/pio device monitor -b 115200 # serial output
```

The platform is pinned to `espressif32@7.0.1` (ESP-IDF 6.0.1). After changing `sdkconfig.defaults`, delete the generated `sdkconfig.esp32dev`, or the change is ignored.

## Git

Commit finished changes without asking; the user wants this.

This folder is its own repository. The parent folder, `~/Desktop/Coding`, is a separate repository with unrelated staged files; do not commit there.
