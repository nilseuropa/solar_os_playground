# LiveScript Mandelbrot Zoom

Run a 500-frame zoom into the Mandelbrot set. The example uses an ESP32-S3
shader and submits RGB565 frames through SolarOS. It adapts the frame to the
primary display and prints timing and presentation totals on exit.

```text
pkg install livescript
playground install mandelbrot-livescript
playground run mandelbrot-livescript
```

The adaptation is based on Yves Bazin's ShaderMandelbrot example. The MIT
license is included in the [source](mandelbrot_direct.sc).
