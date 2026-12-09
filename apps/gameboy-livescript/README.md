# Game Boy Emulator

An emulator of the first Game Boy (DMG) as one script: the CPU with every instruction, MBC1, MBC3 and MBC5 cartridges, the timer, interrupts, background, window and sprites. No sound. The picture is shown 3x in the middle of the screen.

It lists the `.gb` files in its own folder, `/flash` and `/sdcard`. No cartridge is included: copy your own homebrew or legally owned ROMs to the device first (the Game Boy Library app downloads homebrew).

Requires SolarOS 4.19.3 or later on an ESP32-S3 with PSRAM, native module
support, a display, a keyboard, and LiveScript 0.8.1 or later. The game
scales to fit the display and preserves its aspect ratio.

```text
pkg install livescript
playground refresh
```

Press `q` when the catalog refresh finishes, then install and run the game.

```text
playground install gameboy-livescript
playground run gameboy-livescript
```

- Arrow keys or Z/Q/S/D for the cross, K or Space for A, J or B for B.
- Enter for Start, Tab or Backspace for Select, Escape back to the cartridge list.
- Ctrl+C to exit.

Yves Bazin wrote Game Boy Emulator for ESPLiveScript; it comes from solarOSmatouch's
examples and was adapted for SolarOS displays.
[LiveScript source](https://github.com/hpwit/solaros-livescript/blob/main/examples/gameboy.sc) · [MIT license](LICENSE)
