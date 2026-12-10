# Wickwire

Wickwire and the Haunted Keep. Wick, a small clockwork fox with a candle in his chest, climbs a haunted keep: the courtyard, the grand staircase, the ghost gallery, the rooftops, the little moons above the towers, and the bell tower where the Bell-Wraith waits. All rendered by the script: textured polygons, a depth buffer, lighting and fog.

Requires SolarOS 4.19.3 or later on an ESP32-S3 with PSRAM, native module
support, a display, a keyboard, and LiveScript 0.8.2 or later. The game
scales to fit the display and preserves its aspect ratio.

```text
pkg install livescript
playground refresh
```

Press `q` when the catalog refresh finishes, then install and run the game.

```text
playground install wickwire-livescript
playground run wickwire-livescript
```

Playground installs `wickwire.wad` beside `wickwire.sc`, where LiveScript loads it
before the game starts. Keep the two files together if you copy the game to
another directory.

Letter keys below refer to their US QWERTY positions.

- Up/Down or W/S to run and step back. Left/Right or A/D to turn.
- Space or K to jump (again in the air for a second jump), F or J to spin.
- M to switch between full screen and a window, P to show the time a picture takes.
- Enter to pause, Escape to leave. Ctrl+C to exit.

Yves Bazin wrote Wickwire for ESPLiveScript; it comes from solarOSmatouch's
examples and was adapted for SolarOS displays.
[LiveScript source](https://github.com/hpwit/solaros-livescript/blob/main/examples/wickwire.sc) · [MIT license](LICENSE)
