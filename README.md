<!-- TODO: replace with the real demo GIF: 1280x720, about 10 seconds, under 10 MB -->
<p align="center">
  <img src="docs/images/demo-placeholder.svg" alt="Placeholder for a demo of typing on the keyboard while the board predicts the next key" width="800">
</p>

<h1 align="center">Smart Magic Keyboard</h1>

<p align="center"><strong>Teaching an old keyboard to think ahead.</strong></p>

<p align="center">
  <a href="#how-it-works"><strong>How it works</strong></a> ·
  <a href="#whats-next">What's next</a> ·
  <a href="#build-it">Build it</a> ·
  <a href="#license">License</a>
</p>

This project gives a 2015 Apple Magic Keyboard a brain of its own. A tiny circuit board reads each key you press, guesses the next one, and passes your typing on to your laptop.

**There is nothing to install on your laptop.** The smart part travels with the keyboard, so your laptop just sees a normal Bluetooth keyboard.

## How it works

1. **You type.** The keyboard sends each key to the board over Bluetooth.
2. **The board reads it.** It's an ESP32, a small, low-cost computer with Bluetooth built in.
3. **It guesses your next key.** A tiny transformer, the kind of AI model behind chatbots, runs on the board.
4. **Your laptop gets the result.** It arrives over Bluetooth, like typing from any other keyboard.

## The keyboard does the thinking

Why squeeze an AI model onto a tiny board when the laptop is far more powerful? **Because then the keyboard is smart on its own.**

- **No app.** Nothing to download, update or keep running on the devices you type on.
- **No extra cable.** The board draws its power from the keyboard.
- **No cloud.** Your typing is never sent over the internet.

## What's next

**Working today:** the board pairs with the keyboard, reconnects by itself and reads every key. For now it is powered by USB and shows the keys on a computer.

**Still to come:**

- The Bluetooth link to the laptop
- Next-key prediction on the board
- Power from the keyboard

## Build it

This sets up the part that works today. You load the software onto the board once, from any computer.

**You need:**

- An Apple Magic Keyboard, **model A1644** (the 2015 one with a Lightning port). Other models are refused.
- An ESP32 development board with 4 MB of storage. Tested on an ELEGOO board with the ESP32-D0WD-V3 chip.
- A USB data cable
- [Git](https://git-scm.com/downloads) and [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html), the tool that loads the software

**1. Load the software.** Plug in the board, then run:

```bash
git clone https://github.com/dpan00r/smart-magic-keyboard.git
cd smart-magic-keyboard/keyboard-host
pio run -t upload
pio device monitor
```

**2. Pair the keyboard.** Turn it off and on again. The board's light blinks slowly while searching and stays on once connected.

**3. Type something.** Each key appears on your screen:

```text
  down h (0x0b)
  up   h (0x0b)
```

To pair again, hold the board's BOOT button for 3 seconds.

> **Keep the output private.** It contains everything you type, including passwords.

The firmware is written in C with ESP-IDF, the chip maker's toolkit. See the [developer notes](CLAUDE.md) for the code layout, light patterns and hardware details.

## License

[MIT](LICENSE)

Not affiliated with Apple. Magic Keyboard is a trademark of Apple Inc.
