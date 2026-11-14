# Photo Album

Turn a folder of photos into a digital picture frame. Images fill the screen
as far as their aspect ratio allows, centered on white without cropping or
stretching. The slideshow loops in filename order, ignoring letter case.

```text
playground install photo-album
playground run photo-album /sdcard/photos
playground run photo-album /sdcard/photos --seconds 30
```

The directory is required. `--seconds` sets how long each photo is shown and
defaults to **10 seconds**. Positive fractional seconds are accepted, down to
0.001 seconds; choose an interval appropriate for the display's refresh speed.
Quote paths that contain spaces. `--help` prints usage and controls.

Run from a display shell. From telnet, launch onto a ready target from
`display list`, using the entry path for the actual installation storage:

```text
session create python display0 /sdcard/playground/python/photo-album/album.py /sdcard/photos --seconds 10
```

Use `/flash/playground/python/photo-album/album.py` for a flash installation.

| Control | Action |
| --- | --- |
| Right, Down, Enter | Next photo |
| Left, Up | Previous photo |
| Space | Pause or resume the remaining display time |
| I | Toggle filename, photo count, and controls |
| Q, Escape | Exit |
| App-exit key | Interrupt and exit |

Photos appear without captions by default. Pausing shows the photo details;
manual navigation also works while paused. Rotation redraws the current photo
to fit the new dimensions. The display refreshes only when its content changes,
and a single-photo album stays on screen without periodic redraws.

Only JPEG (`.jpg`, `.jpeg`), PNG, GIF, and WebP files directly inside the folder
are included. Hidden files, subfolders, and other extensions are ignored.
Animations are not played; GIF uses its first frame, and animated WebP may be
rejected by the firmware decoder. The folder is scanned once at startup;
restart to pick up added photos. Up to 512
filenames are held in memory. Larger folders produce an error rather than
silently leaving photos out. Unreadable, corrupt, oversized, or memory-limited
images are reported and skipped for the remainder of that run. An album with
no readable images returns to the shell. Source files are never modified.

Requires SolarOS **4.13.9+**, Python, the **media.image** firmware package, PSRAM,
and a graphics display. The script checks for the optional image API. Images
are decoded one at a time into native memory and released on advance or exit;
no Python pixel arrays or network connection are needed. Current firmware
accepts image files up to 4 MiB and decoded images up to 2,097,152 pixels,
subject to available PSRAM. Resize large camera originals before copying them
to the device; scaling to the display happens after decoding. For example,
1024x768 uses less memory than a full-resolution camera photograph. Color and
dithering follow the display's capabilities. The interval excludes loading
the next image; physical panel refresh adds its own latency.
