# BL3D

Look down into a 5 × 5 well and stack falling pieces. Each piece starts flat
and rotates in three dimensions. The falling piece appears as a wireframe.
Once it locks, its cubes take on the colors of the layers they occupy.

Fill an entire layer to clear it and move the stack deeper. Completed layers
highlight briefly before the next piece appears. Clearing multiple layers
with one piece earns more points. On color displays, pieces start by falling
one step every two seconds and speed up every 1,000 points. The round ends
when a new piece cannot enter the well.

Requires SolarOS 4.19.3 or later on an ESP32-S3 with PSRAM, native module
support, a display of at least 96 × 64 pixels, a keyboard, and LiveScript
0.7.0 or later.

```text
pkg install livescript
playground refresh
```

Press `q` when the catalog refresh finishes, then install and run the game.

```text
playground install bl3d
playground run bl3d
```

| Key | Action |
| --- | --- |
| Enter | Start a round or play again |
| Left / J, Up / I, Down / K, Right / L | Move across the mouth of the well |
| Q / A | Rotate around X in opposite directions |
| W / S | Rotate around Y in opposite directions |
| E / D | Rotate around Z in opposite directions |
| Space | Drop and lock the piece |
| P | Pause or resume |
| Escape or Ctrl+C | Exit |

The 4:3 layout is centered on wider displays. Narrow screens put the
score below the well. Where space allows, the landing map shows the falling
piece's footprint. Dots mark columns that already contain blocks.

On color displays, each depth has its own color, with green on the bottom
layer and a black background. Monochrome displays use dark graphics and
grayscale shading on white, with slower gravity to allow for panel refresh.
