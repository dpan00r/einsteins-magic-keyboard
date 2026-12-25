# AGENTS.md

Developer notes for Einstein's Magic Keyboard, for people and coding agents. `CLAUDE.md` only imports this file, so edit this one.

## Status

- `blink-test/`: Arduino LED test. Flashed and confirmed working.
- `keyboard-host/`: ESP-IDF firmware that pairs with the A1644 and prints keypresses over USB serial. Tested on the board on 2026-12-25: pairing, forgetting and pairing again, reconnecting after a power cycle, and letter, Shift, Fn, Eject and arrow keys.
- `keyboard-device/`: ESP-IDF firmware that makes the board a Bluetooth keyboard for the laptop, without the A1644. The user confirmed on 2026-12-25 that it works with the Mac and with an Android phone, one at a time (only one device is remembered).
- `keyboard-bridge/`: ESP-IDF firmware that runs both links and passes keys through. On 2026-12-25 it was flashed and reconnected to the saved A1644 with both radios on. The user confirmed on 2026-12-25 that typing through to the Mac works. An earlier long delay is fixed; see "Typing delay" below.

Goal: Magic Keyboard -> ESP32 -> laptop, both links over Bluetooth, with a small model on the ESP32 that predicts the next key. Order agreed with the user: `keyboard-device` alone (done), then both links in one firmware (`keyboard-bridge`, done), then the prediction. The user decided that the prediction does the same as https://github.com/narasim-teja/makes-sense, with its published model and no training for now.

## Shared code (`components/`)

- `board` (NVS, Bluetooth start, LED, BOOT button), `kb_host` (link to the A1644) and `kb_device` (link to the computer) are used by all three firmwares, each of which only has its own `main.c`. A change here affects every firmware that uses it: build them all. Last checked on the board on 2026-12-25: `keyboard-bridge` with typing, media keys, switching the A1644 off while a key is held, reconnecting, and forgetting and pairing the A1644 again; `keyboard-device` only reconnecting to the Mac; `keyboard-host` only starting and locking without a key.
- Each firmware lists its components in its top `CMakeLists.txt` with `list(APPEND EXTRA_COMPONENT_DIRS ...)`. `set` would remove PlatformIO's own entries.

- `partitions.csv` in the top folder is shared by all three firmwares.
- When the A1644 disconnects, `kb_host` itself sends an empty key report, so no firmware has to release keys.

## Firmware (`keyboard-host/src`)

- `kb_host.c`: finding, pairing and reconnecting. Reports leave through one callback, which is where later features attach.
- `scan_log.c`: lists every discoverable Bluetooth Classic device during a search, for troubleshooting. It has no effect on pairing.
- `main.c`: prints raw and decoded reports. Holding BOOT for 3 seconds forgets the keyboard.
- Only vendor `0x004C`, product `0x0267` (A1644) is allowed. The ID is read over SDP before pairing. Keep this check: the ESP-IDF HID host accepts incoming connections from any device by default.
- Pairing is refused once a keyboard is saved, so a device copying its address cannot replace it. To pair again, hold BOOT.
- The A1644 pairs without a code. Requests for a PIN (the old way of pairing) are always refused. Key reports are 10 bytes with ID `0x01` (layout in `components/kb_host/include/a1644_report.h`); report `0x90` appears to carry the battery level.
- The serial output contains everything typed on the A1644. Do not commit or share logs.

## Firmware (`keyboard-device/src`)

- The laptop link uses Bluetooth Low Energy, not Classic: in ESP-IDF the Classic HID host and HID device register the same L2CAP channels, so they cannot run together. BLE also works with phones.
- `kb_device.c`: advertising, pairing and sending reports. `main.c`: BOOT button and test word.
- Pairing shows a code on the computer and on serial; a short press on BOOT accepts it. Pairing without a code is refused, and so is any new pairing once a computer is saved.
- Once connected, a short press on BOOT types "hello". Holding it for 3 seconds forgets the computer; remove the keyboard on the computer too.
- Reports are only sent after encryption is confirmed (`s_ready`). `esp_hid` alone does not check this.
- Computers may cache the report descriptor: after changing it, forget and pair again.

## Firmware (`keyboard-bridge/src`)

- `main.c` forwards reports and handles BOOT; `apple_keys.c` gives Fn, Eject and the top row their meaning; `assistant.c` puts the model between the keys and the computer; `typist.c` types to the computer and remembers what it has; `us_layout.c` maps keys to characters; `usages.h` names the HID usages. The rest is in `components/`.
- The A1644 only reports F1 to F12 and the state of Fn. macOS translates these itself only for keyboards with Apple's vendor ID, so `apple_keys.c` does it: top row = printed functions, Fn + top row = F1 to F12, Fn + arrows/Backspace/Return = Home/End/Page Up/Page Down/forward delete/Enter. F5 and F6 have no printed function. The macOS setting "Use F1, F2, etc. keys as standard function keys" is not expected to have an effect.
- Fn is sent as the Globe key (consumer usage `0x29D`), because Apple's open-source driver ignores Apple's own Fn usage from other vendors. Media keys, Eject and Globe share report 2.
- Added on 2026-12-25, and the user confirmed that the keys work after pairing the Mac again.
- Every report lists all held keys. If the queue fills, the oldest report is dropped so that the final release always arrives.
- `esp_hidd_dev_input_set` waits without a time limit and hangs if the computer disconnects at that moment; `gatts_cb` in `kb_device.c` ends the wait.
- Never log which keys were pressed; the log only has counts, delays and free RAM.
- BOOT: short press accepts a pairing code; hold 3 seconds and let go to forget the computer, 8 seconds for the A1644.
- Typing delay, measured on 2026-12-25 with both links up: the Mac sets a 15 ms interval with latency 22, and the ESP32 then took 313 ms on average until a report was acknowledged. `kb_device.c` asks for 15 ms and latency 0 again whenever the computer changes it, up to five times per connection: 27 ms on average. The Mac refused 11.25 ms.
- `kb_host.c` never calls a saved keyboard; it waits for the A1644 to call, which it does when switched on or when a key is pressed. Do not bring back a call from the board: when the board calls after a reset, the A1644 behaves as if it has no key and starts a new pairing, `may_pair` refuses it, authentication fails (reason 5), and ESP-IDF deletes the saved key. Why the A1644 does this is not known. Measured on 2026-12-25: all 11 resets where the board called with a saved key failed; when the A1644 called, the same saved key worked, including 4 of 4 script resets with this fix (connected about 7 seconds after each reset). Whether it also calls without a key press was not checked. The fix was run in `keyboard-bridge` only; the other two firmwares were built.
  - Some failed authentications (reasons 5 and 6) still make ESP-IDF delete the saved key (`btc_dm_auth_cmpl_evt`), and a device copying the A1644's address may be able to cause one. `kb_host.c` then locks (`lock_out`): LED error pattern, no connections, no search, also after a restart, until BOOT forgets the keyboard. The saved address in NVS (`kb_host`/`bda`) without a key is what marks this state; do not erase it anywhere but in `kb_host_forget`. Checked on 2026-12-25 with `keyboard-host` and a saved address without a key: it locks at start. Locking while running, after a real failed authentication, was not tested.
- PlatformIO does not notice changes to `components/*/CMakeLists.txt`: `touch` the `CMakeLists.txt` of the firmware, or the change is ignored.
- The A1644 chooses a 15 ms sniff interval itself, so Bluedroid's sniff settings have no effect.
- The 36 KB model from https://github.com/narasim-teja/makes-sense, timed on this board with both links up: 3.2 ms a step from flash, 2.3 ms with the weights in RAM (9.9 and 7.3 ms before the speed settings in `sdkconfig.defaults`). Running it on core 1 did not slow the reports. It now runs in the bridge, from flash; see "The model" below.

## The model (`components/makes_sense`, `keyboard-bridge/src/assistant.c`)

- `components/makes_sense/engine` and `keyboard` are unchanged copies; do not edit them. Sources and versions are in the README there.
- `assistant.c` replaces the original's QMK glue (`qmk/ms_qmk.c`). It has no ESP-IDF calls, and neither have `typist.c` and `us_layout.c`. Test them on the Mac with `keyboard-bridge/test/run.sh`. On 2026-12-25 it gave the same text as the original's own simulator on 1,500 lines (typed with `run.sh --lines`).
- Tab accepts a suggestion. Fn + Space cycles teacher (the default, chosen by the user on 2026-12-25), ghost text, Tab-only and off. Teacher is not in the original: the user asked for it on 2026-12-25 because suggestions feel too slow. It only fixes the word just typed, after its space, with the same rules as ghost text, and never suggests; Enter is still held on a secret or abuse. Tested on the Mac, and the user confirmed that the demo video in the README (recorded on 2026-12-25) shows it on the board, fixing "teh" and "beautifl". Holding Enter in this mode was not checked on the board. Unlike the original, Tab-only does not fix typos: the user expects nothing to change there without Tab. Fn + Y types the mode and the average time of a model step, such as `ghost text, 3.2 ms`, with nothing after it. The original's key lights are not possible: the A1644 has no backlight. US layout and English only.
- `forward_task` on core 1 runs the model and is the only task that sends keys. Bluetooth runs on core 0. The model works in pieces of one layer, so a key waits for one piece at most.
- Text that the model types costs one Bluetooth report per letter, and selecting it two per letter: 15 reports for 4 letters. Keys pressed meanwhile wait in the queue.
- Bluetooth refuses reports (`Send Input Indicate Failed: -1`) while its buffer is full, seen when the model typed much at once. `send_with_retry` in `main.c` tries for about 1 second; with 50 ms, reports were lost. The user confirmed on the board that Fn + Y then typed its whole line, 40 letters at the time.
- The Globe key is only sent once another key is pressed or Fn is released, so that Fn + Space does not look like Globe pressed alone, which macOS acts on.
- Never define `KB_TRACE`: it reports typed words.
- Started on the board on 2026-12-25 with the Mac connected: 110 KB of RAM free, and at least 90 KB while typing. Handing a report to Bluetooth took about 1 ms on average, and a key about 1.1 ms from arrival. The user confirmed that ghost text works. `typist.c`, `us_layout.c` and `usages.h` were split off later that day: on the Mac the reports were identical to those of the code before, for 225,181 reports of simulated typing, but this version was only built, not run on the board.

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
