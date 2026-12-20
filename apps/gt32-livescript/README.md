# GT 32

Explore a 3D city on foot or by car, with traffic, pedestrians, and missions.

Requires SolarOS 4.19.8 or later on an ESP32-S3 with PSRAM, native module
support, a display, a keyboard or a touch screen, and LiveScript 0.10.0 or
later. LiveScript compiles the game when it starts.

```text
pkg install livescript
playground refresh
```

Press `q` when the catalog refresh finishes, then install and run the game.

```text
playground install gt32-livescript
playground run gt32-livescript
```

Playground installs `gt32.wad` beside `gt32.sc`, where the game loads it.
Keep the two files together if you copy the game to another directory.

- Arrow keys or Q/D/Z/S to drive and walk. Enter or E to select or enter and
  exit a car.
- Space to brake, V to change the view, W to raise the wanted level, and T to
  advance the time of day.
- Escape to return to the title screen. Ctrl+C to exit.

On a touch screen, with one finger (the zones scale with the display):

- The left and right edges steer; their upper half also accelerates.
- The top middle accelerates, the bottom middle brakes or reverses.
- The centre brakes (left half) or selects and enters a car (right half).
- The corners are Escape (top left), the view (top right), the time of day
  (bottom left) and the wanted level (bottom right).
- On the title screen, tap the centre-right to start or **Quit** in the
  top-left corner to return to the shell. From the game, tap the top-left
  corner to reach the title screen, lift your finger, then tap **Quit**.

Yves Bazin adapted the compiler's CitySandbox example for SolarOS LiveScript.
[LiveScript source](https://github.com/nilseuropa/solaros-livescript/blob/main/examples/gt32.sc) · [MIT license](LICENSE)
