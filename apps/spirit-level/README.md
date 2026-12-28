# Spirit Level

Turns a board with a motion sensor into a spirit level for shelves, pictures,
and tables.

- Stand any edge of the device on a surface to read its slope in degrees and in
  millimetres per metre. The screen says which side is high.
- Lay the device flat to level a surface in both directions.

The picture turns by itself to suit the edge the device stands on. The app
needs a graphics display of at least 120 pixels on its short side and an
accelerometer. It stops with `no motion sensor found` on boards without one.

Launch with `playground run spirit-level`.

## Controls

- Up or Enter calibrates the current position.
- Down cancels a calibration.
- Escape or Q quits.

On the reTerminal Sticky, tap Up to calibrate and hold Down for two seconds to
quit. A board without a keyboard or an exit button can use its power key:
`setterm powerkey long app-exit`.

## Calibration

Calibrate each position before relying on it. The surface does not have to be
level.

1. Put the device in position and press Up. Hold it still.
2. Turn it around on the same spot, with the same edge down, and press Up
   again. When it lies flat, turn it half a turn.

Each edge and the flat position keep their own correction in `/level.cal`.
Delete that file to start over.

## Other boards

The sensor position of the Seeed reTerminal Sticky is built in. Other boards
ask for it on the first run: stand the device up with the text upright and
press Up, then lay it flat with the screen up and press Up. The answer is kept
in `/level.cal`.

## Display orientation

Leave the display orientation alone while the app runs, and stop the `gestures`
job if it turns the display. If the display is not at its default orientation,
pass the current one, for example `playground run spirit-level 90`.

Tested on a Seeed reTerminal Sticky running SolarOS 5.0.0. Setup on other
boards was tested with a simulated sensor only.
