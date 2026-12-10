# Neon Racer

A hover ship races three rivals over three laps of a neon track at sunset, with hills, curves and boost pads, the ships drawn as lit 3D models. Lap time, best lap, place and speed are shown. The race runs by itself until Space is pressed; the ship accelerates on its own.

Requires SolarOS 4.19.3 or later on an ESP32-S3 with PSRAM, native module
support, a display, a keyboard, and LiveScript 0.8.2 or later. The game
scales to fit the display and preserves its aspect ratio.

```text
pkg install livescript
playground refresh
```

Press `q` when the catalog refresh finishes, then install and run the game.

```text
playground install neonracer-livescript
playground run neonracer-livescript
```

Letter keys below refer to their US QWERTY positions.

- Left/Right or A/D to steer (each press steers a bit more), Down or S to brake.
- Space to start a race, Escape to give it up. Ctrl+C to exit.

Yves Bazin wrote Neon Racer for ESPLiveScript; it comes from solarOSmatouch's
examples and was adapted for SolarOS displays.
[LiveScript source](https://github.com/hpwit/solaros-livescript/blob/main/examples/neonracer.sc) · [MIT license](LICENSE)
