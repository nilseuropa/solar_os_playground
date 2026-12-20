# Music 3D

A 3D model, a shaded torus of 128 faces, turning over a starfield while the
synthesizer plays a tune in the background: a melody, a bass and an arpeggio
over A minor, F, C and G, looped. The torus pulses on the beat.

`playMusic()` hands the tune, written in MML, to a player that runs on core 0
while the script draws: each frame the faces are turned, the ones facing away
dropped, shaded by their angle to a light, sorted from far to near and filled
one row at a time with `vfill16()`, at half the screen's size, then shown
enlarged by `presentCanvas()`.

Requires SolarOS 4.19.8 or later on an ESP32-S3 with PSRAM, native module
support, a display, audio output, and LiveScript 0.11.0 or later (the sound
functions).

```text
pkg install livescript
playground install music3d-livescript
playground run music3d-livescript
```

Press any key or Ctrl+C to stop it. It prints how many frames it drew and how
many a second.

[View the source](music3d.sc) · [MIT license](LICENSE)
