# Prism Break

A brick breaker: patterned, bevelled bricks (silver ones take two hits, gold ones none), a scrolling background, sparks and a ball trail. Capsules fall from some bricks: W widens the paddle, M gives three balls, S slows the ball, + is a life. The game plays itself until Space is pressed.

Requires SolarOS 4.19.3 or later on an ESP32-S3 with PSRAM, native module
support, a display, a keyboard, and LiveScript 0.8.2 or later. The game
scales to fit the display and preserves its aspect ratio.

```text
pkg install livescript
playground refresh
```

Press `q` when the catalog refresh finishes, then install and run the game.

```text
playground install prismbreak-livescript
playground run prismbreak-livescript
```

Letter keys below refer to their US QWERTY positions.

- Left/Right or A/D: the paddle keeps moving that way; Down or S stops it.
- Space to start and to serve, Escape to give the game up. Ctrl+C to exit.

Yves Bazin wrote Prism Break for ESPLiveScript; it comes from solarOSmatouch's
examples and was adapted for SolarOS displays.
[LiveScript source](https://github.com/hpwit/solaros-livescript/blob/main/examples/prismbreak.sc) · [MIT license](LICENSE)
