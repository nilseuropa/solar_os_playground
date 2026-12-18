# Ball Shader

A chrome ball bouncing over a checkerboard, ray traced every frame. The
function `scene` is a LiveScript shader: the compiler turns it into the
ESP32-S3's PIE vector instructions and runs it on 8 pixels at a time. The
400 x 240 scene is centered, and scaled down to fit a smaller display.

Requires SolarOS 4.19.3 or later on an ESP32-S3 with PSRAM, a display, and
LiveScript 0.9.0 or later (ESPLiveScript 2.5.0, which has the shaders).

```text
pkg install livescript
playground install ballshader-livescript
playground run ballshader-livescript
```

Press Ctrl+C to stop it.

[View the source](ballshader.sc) · [MIT license](LICENSE)
