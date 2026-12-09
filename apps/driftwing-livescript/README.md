# Driftwing

Fly the little red courier plane of Driftwing Post over a voxel landscape of four regions: the Hundred Isles, the Red Canyons, the Frost Peaks and the Ember Coast. Each route is a course of gates to fly through before the time runs out, with letters to gather; Free Flight has no gates and no clock.

Requires SolarOS 4.19.3 or later on an ESP32-S3 with PSRAM, native module
support, a display of 800x480 (the MaTouch 7-inch panel's frame buffer), a
keyboard, and LiveScript 0.8.0 or later. LiveScript compiles the game when
it starts.

```text
pkg install livescript
playground refresh
```

Press `q` when the catalog refresh finishes, then install and run the game.

```text
playground install driftwing-livescript
playground run driftwing-livescript
```

Playground installs `driftwing.wad` beside `driftwing.sc`, where LiveScript loads it
before the game starts. Keep the two files together if you copy the game to
another directory.

- Left/Right or Q/D/A to bank and turn, Up/Down or Z/S/W to climb and dive.
- Space or K to boost, C to change the camera, U/J to tilt it, T for the time of day (Free Flight).
- M to switch between full screen and a window, P to show the time a picture takes.
- Enter to pause, Escape to leave. Ctrl+C to exit.

Yves Bazin wrote Driftwing for ESPLiveScript; it comes from solarOSmatouch's
examples, unchanged but for the colour byte order.
[LiveScript source](https://github.com/hpwit/solaros-livescript/blob/main/examples/driftwing.sc) · [MIT license](LICENSE)
