# Vault 13H

A first-person maze shooter in the style of the early-90s VGA games: a 320x240 picture in the 256 colours of the VGA default palette. Reach the green EXIT panel; drones guard the vault and take two hits each. Gold is score, red-cross kits are health, green boxes are ammo. Each level changes the look: keep, crypt, base.

Requires SolarOS 4.19.3 or later on an ESP32-S3 with PSRAM, native module
support, a display, a keyboard, and LiveScript 0.8.2 or later. The game
scales to fit the display and preserves its aspect ratio.

```text
pkg install livescript
playground refresh
```

Press `q` when the catalog refresh finishes, then install and run the game.

```text
playground install vault13h-livescript
playground run vault13h-livescript
```

Letter keys below refer to their US QWERTY positions.

- Arrow keys or WASD to walk and turn (held).
- Space to fire and to start; 1, 2 or 3 on the title screen picks the look to start in.
- Escape to quit. Ctrl+C to exit.

Yves Bazin wrote Vault 13H for ESPLiveScript; it comes from solarOSmatouch's
examples and was adapted for SolarOS displays.
[LiveScript source](https://github.com/hpwit/solaros-livescript/blob/main/examples/vault13h.sc) · [MIT license](LICENSE)
