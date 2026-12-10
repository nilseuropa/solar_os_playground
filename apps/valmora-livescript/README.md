# Valmora

Valmora: The Sundered Crown. A top-down adventure in the style of the early role-playing games: a world map, towns to talk in, dungeons to light with a torch, three shards to find and a sorcerer to end.

Requires SolarOS 4.19.3 or later on an ESP32-S3 with PSRAM, native module
support, a display, a keyboard, and LiveScript 0.8.2 or later. The game
scales to fit the display and preserves its aspect ratio.

```text
pkg install livescript
playground refresh
```

Press `q` when the catalog refresh finishes, then install and run the game.

```text
playground install valmora-livescript
playground run valmora-livescript
```

Playground installs `valmora.wad` beside `valmora.sc`, where LiveScript loads it
before the game starts. Keep the two files together if you copy the game to
another directory.

Letter keys below refer to their US QWERTY positions.

- Arrow keys or WASD to walk; walk into someone to talk, into a monster to fight.
- M to heal (Mend, 4 magic), F then a direction for a fire bolt (Spark, 3 magic), P for a potion, Space to wait a turn.
- Enter for the next page, Escape to leave. Ctrl+C to exit.

Yves Bazin wrote Valmora for ESPLiveScript; it comes from solarOSmatouch's
examples and was adapted for SolarOS displays.
[LiveScript source](https://github.com/hpwit/solaros-livescript/blob/main/examples/valmora.sc) · [MIT license](LICENSE)
