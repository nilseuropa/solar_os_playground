# Ironforge

A first-person shooter with the technology of the mid-90s: a grid of cells, each with its own floor and ceiling height, stairs, ledges, pits, the sky, textured floors and ceilings, lighting per cell, doors, a key and an exit switch. Original level and monsters.

The monster, face, weapon, pickup and title art in `ironforge.wad` comes from the Freedoom project under its BSD licence (`ironforge-freedoom-COPYING.txt`). This is the biggest script in the catalog: compiling it takes several minutes.

Requires SolarOS 4.19.3 or later on an ESP32-S3 with PSRAM, native module
support, a display, a keyboard or a touch screen, and LiveScript 0.10.0 or
later (for the touch screen). The game scales to fit the display and
preserves its aspect ratio.

```text
pkg install livescript
playground refresh
```

Press `q` when the catalog refresh finishes, then install and run the game.

```text
playground install ironforge-livescript
playground run ironforge-livescript
```

Playground installs `ironforge.wad` beside `ironforge.sc`, where LiveScript loads it
before the game starts. Keep the two files together if you copy the game to
another directory.

Letter keys below refer to their US QWERTY positions.

- Arrow keys or WASD to walk and turn.
- Space to fire (hold for more) and to start a game; E or Enter to use a door or the exit switch.
- G or Tab for the next weapon, Escape to quit. Ctrl+C to exit.

On a touch screen, with one finger (the zones scale with the display):

- The left and right edges turn; their upper half also walks forward.
- The top middle walks forward, the bottom middle walks back.
- The centre fires (left half, also starts a game) or uses (right half).
- The top-right corner selects the next weapon; the top-left corner quits.

Yves Bazin wrote Ironforge for ESPLiveScript; it comes from solarOSmatouch's
examples and was adapted for SolarOS displays.
[LiveScript source](https://github.com/hpwit/solaros-livescript/blob/main/examples/ironforge.sc) · [MIT license](LICENSE)
