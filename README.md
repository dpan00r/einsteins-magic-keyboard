<h1 align="center">Einstein's Magic Keyboard</h1>

<p align="center"><strong>An ESP32 between an Apple Magic Keyboard and a computer with a tiny on-device transformer for typo fixes and word completion</strong></p>

<p align="center">
  <a href="#how-it-works"><strong>How it works</strong></a> ·
  <a href="#roadmap">Roadmap</a> ·
  <a href="#build-it">Build it</a> ·
  <a href="#license">License</a>
</p>

<!-- TODO: replace with the real demo GIF: 1280x720, about 10 seconds, under 10 MB -->
<p align="center">
  <img src="docs/images/demo-placeholder.svg" alt="Placeholder for a demo of typing on the keyboard while the ESP32 predicts the next key" width="800">
</p>

**Why is this cool:**
This setup utilizes the keyboard together with the ESP32 to be standalone, so no software on the laptop and no cloud is required. This project also proves the point that even small devices like the ESP32 are capable of running inference in an actual use case :)

## How it works

```text
Magic Keyboard ──Bluteooth Classic──> ESP32 + transformer ──BLE──> laptop
```

1. **Receive.** The ESP32 acts as a Bluetooth Classic HID host, the role a computer normally plays, and reads the raw key reports.
2. **Predict.** A small transformer on the ESP32 predicts the next key.
3. **Forward.** The laptop sees a normal Bluetooth keyboard.

## Roadmap

- [x] Pair with the keyboard and reconnect after a power cycle
- [x] Decode key reports and print them over USB serial
- [x] Bluetooth link to a laptop or phone
- [x] Both links at once, including Fn, Eject and the media keys
- [x] Word completion, typo fixes and a guard on Enter, with the model from [makes-sense](https://github.com/narasim-teja/makes-sense)
- [ ] Support for all Magic Keyboards, not only the A1644
- [ ] Support for all keyboard layouts, not only US
- [ ] Support for the S1 model
- [ ] Maybe: support for ESP32-S3 dev boards, with a wired connection

For now, the firmware only pairs with the A1644. It checks the vendor and product ID (`004C:0267`) before pairing, and refuses new pairings once a keyboard is saved. If the saved pairing key is ever lost, it locks instead of pairing again, until you forget the keyboard with the BOOT button.

## Latency

The first bridge build took 313 ms to get a key report confirmed by the Mac. It now takes 27 ms.

The Mac lets Bluetooth keyboards skip up to 22 turns to save power, and the ESP32 was sitting on key reports until its next mandatory one. The firmware now politely declines. A 36 KB transformer running on the second core doesn't slow it down.

## Build it

You need a Magic Keyboard A1644 (2015, Lightning), an ESP32 board with Bluetooth Classic and 4 MB flash, and [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html). Tested on an ELEGOO board with an ESP32-D0WD-V3.

```bash
git clone https://github.com/dpan00r/einsteins-magic-keyboard.git
cd einsteins-magic-keyboard/keyboard-bridge
pio run -t upload
pio device monitor
```

1. **Keyboard:** turn it off and on to pair.
2. **Computer:** connect to "Einstein's Magic Keyboard" in the Bluetooth settings. If the code there matches the one in the serial monitor, accept it and press BOOT.

After a restart, press a key to reconnect the keyboard. The LED stays on once both links are up.

### Typing with it

| Keys | Effect |
|---|---|
| Tab | Accept the suggestion (ghost text and Tab-only) |
| Fn + Space | Next mode |
| Fn + Y | Type the current mode and the time of one model step |

| Mode | Suggestions | Typo fixes |
|---|---|---|
| Teacher (at start) | None | After the space |
| Ghost text | Appear, selected, when you pause | After the space |
| Tab-only | Typed only when you press Tab | None |
| Off | None | None |

In every mode except off, Enter is held once if the message seems to contain a secret or abuse. Press it again within 3 seconds to send anyway. The model knows English and assumes a US keyboard layout. Teacher mode has only been tested on a computer so far, not on the board.

### Pairing

| BOOT button | Effect |
|---|---|
| Short press | Accept the pairing code |
| Hold 3 seconds, let go | Forget the computer |
| Hold 8 seconds, let go | Forget the keyboard |

After forgetting the computer, also remove the keyboard in its Bluetooth settings.

### Other firmwares

Each link also has a firmware of its own, for testing. Flashing one replaces the other.

- `keyboard-device`: a Bluetooth keyboard without the A1644. A short press on BOOT types "hello".
- `keyboard-host`: prints each key press as a raw report and a decoded key:

```text
report: 01 00 00 0b 00 00 00 00 00 00
  down h (0x0b)
```

> **The serial output of `keyboard-host` contains everything you type, including passwords.** Don't share logs.

The model code also has tests that run on your computer, with only a C compiler: `keyboard-bridge/test/run.sh`.

Written in C with ESP-IDF 6. Code layout and hardware details are in [AGENTS.md](AGENTS.md).

## License

Copyright 2026 Daniel Panoor. Licensed under [Apache-2.0](LICENSE). `components/makes_sense` is from [makes-sense](https://github.com/narasim-teja/makes-sense), also under [Apache-2.0](components/makes_sense/LICENSE), with its own [notice](components/makes_sense/NOTICE).

Apple, Mac and Magic Keyboard are trademarks of Apple Inc., registered in the U.S. and other countries and regions. This is an independent project, not affiliated with, sponsored by or endorsed by Apple Inc.

## Thanks

Thanks to [@narasim-teja](https://github.com/narasim-teja) for inspiring me with his really cool [project](https://x.com/narasim_reddy/status/2132310626848399662).
