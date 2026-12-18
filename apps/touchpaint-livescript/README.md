# Touch Paint

Paint with a finger. The band at the top of the screen is the palette: touch
a colour to paint with it, or the last box (dark grey) to clear the picture.
A quick stroke stays one line: the points between two touch readings are
filled in.

A small example of LiveScript's touch functions: `touched()` is 1 while a
finger is on the screen, `touchX()` and `touchY()` give where, in the touch
panel's coordinates (`touchWidth()` x `touchHeight()`), scaled here to the
display.

Requires SolarOS 4.19.6 or later on an ESP32-S3 with PSRAM, native module
support, a display with a touch screen, and LiveScript 0.10.0 or later (the
touch functions).

```text
pkg install livescript
playground install touchpaint-livescript
playground run touchpaint-livescript
```

Press Ctrl+C to stop it.

[View the source](touchpaint.sc) · [MIT license](LICENSE)
