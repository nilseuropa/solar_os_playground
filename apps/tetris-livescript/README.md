# Tetris

Fit falling blocks together to clear rows. The game shows your score, cleared
lines, level, and the next piece.

Requires SolarOS 4.19.3 or later on an ESP32-S3 with PSRAM, native module
support, a display, a keyboard, and LiveScript 0.6.0 or later.

```text
pkg install livescript
playground refresh
```

Press `q` when the catalog refresh finishes, then install and run the game.

```text
playground install tetris-livescript
playground run tetris-livescript
```

- Left/Right or Q/D to move, Up or Z to rotate, Down or S to descend.
- Space to drop the piece. Escape ends the round, and Z starts a new one.
- Ctrl+C to exit.

Yves Bazin adapted [Tetris for LiveScript](https://github.com/nilseuropa/solaros-livescript/blob/main/examples/tetris.sc) from the solarOSmatouch example.
