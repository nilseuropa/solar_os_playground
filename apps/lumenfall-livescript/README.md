# Lumenfall

A lantern-bearer's run through four darkened lands: three parallax layers, 16x16 tiles, the creatures of each land and a guardian at the end of every second level. Stomp or shoot creatures, gather glints (100 make a life), touch lantern posts to save your place, and light the beacon at the end of each level.

Requires SolarOS 4.19.3 or later on an ESP32-S3 with PSRAM, native module
support, a display, a keyboard, and LiveScript 0.8.2 or later. The game
scales to fit the display and preserves its aspect ratio.

```text
pkg install livescript
playground refresh
```

Press `q` when the catalog refresh finishes, then install and run the game.

```text
playground install lumenfall-livescript
playground run lumenfall-livescript
```

Playground installs `lumenfall.wad` beside `lumenfall.sc`, where LiveScript loads it
before the game starts. Keep the two files together if you copy the game to
another directory.

Letter keys below refer to their US QWERTY positions.

- Left/Right or A/D to run. Space, Up, W or K to jump (hold to jump higher).
- F, J or X to shoot the lantern-caster; Down or S to crouch, Down and jump to drop through a ledge.
- Enter to pause, Escape to leave. Ctrl+C to exit.

Yves Bazin wrote Lumenfall for ESPLiveScript; it comes from solarOSmatouch's
examples and was adapted for SolarOS displays.
[LiveScript source](https://github.com/hpwit/solaros-livescript/blob/main/examples/lumenfall.sc) · [MIT license](LICENSE)
