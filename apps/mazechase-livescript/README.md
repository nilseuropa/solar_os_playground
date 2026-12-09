# Maze Chase

An orb eats the dots of a maze while four drones hunt it, each its own way. A power cell makes them run away and lets the orb eat them for 200, 400, 800 and 1600 points. An apple shows twice per maze; a cleared maze starts the next, faster level. The game plays itself until Space is pressed.

Requires SolarOS 4.19.3 or later on an ESP32-S3 with PSRAM, native module
support, a display of 800x480 (the MaTouch 7-inch panel's frame buffer), a
keyboard, and LiveScript 0.8.0 or later. LiveScript compiles the game when
it starts.

```text
pkg install livescript
playground refresh
```

Press `q` when the catalog refresh finishes, then install and run the game.

```text
playground install mazechase-livescript
playground run mazechase-livescript
```

- Arrow keys or Z/Q/S/D to move.
- Space to start, Escape to give the game up. Ctrl+C to exit.

Yves Bazin wrote Maze Chase for ESPLiveScript; it comes from solarOSmatouch's
examples, unchanged but for the colour byte order.
[LiveScript source](https://github.com/hpwit/solaros-livescript/blob/main/examples/mazechase.sc) · [MIT license](LICENSE)
