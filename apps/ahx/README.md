# AHX

AHX is a four-channel chiptune tracker for SolarOS. It opens, plays, edits, and
saves Amiga AHX modules, including AHX0 and AHX1. Its monochrome layout puts the
song order above the four track lanes. The instrument page pairs synthesis
parameters with the instrument's performance list. Text uses SolarOS mono fonts
sized for the current canvas. Smaller displays scroll the track lanes or show
one editor pane at a time.

## Run

Install the native C compiler with `pkg install cc` if needed. The tracker
requires an ESP32-S3 with PSRAM, a display of at least 96 × 64 logical pixels, and an
available SolarOS audio output. Start it from a display shell:

```text
playground install ahx
playground run ahx
playground run ahx --file /sdcard/song.ahx
```

The app builds when installed. A filename can also be supplied as the first
argument. The **Files** page can open a different path, save, save as, or create
a blank song. Save As asks before replacing an existing song.

## Controls

| Key | Action |
| --- | --- |
| Arrow keys | Move between fields or adjust the selected setting |
| Enter | Activate a menu item or switch between editor panes |
| Tab, PgUp, PgDn | Move between Tracks, Instrument, Song, Files, and Help |
| Space | Play from the selected position and row, or stop |
| F5 | Play the selected subsong from its start |
| Esc | Cancel a dialog or close the tracker |

On **Tracks**, Enter switches between the order list and track rows. Use
`+` and `-` in the order list to change a lane's track number or transpose.
Orders can share a track, so edits to a shared track appear wherever it is
used. In the grid, use `Z S X D C V G B H N J M` in the note column,
`+`/`-` to select an octave, and `[`/`]` to select the instrument.
Instrument and effect fields accept hexadecimal digits. Backspace or Delete
clears the current step.

On **Instrument**, use Left/Right to adjust synthesis parameters. Enter
switches to the performance list, where `+`/`-` changes notes, waveforms,
and fixed pitch, and hexadecimal digits set the two performance commands.
The piano keys audition the instrument in the parameters pane and enter
notes in the performance list. Edit **Macro steps** to set the list length.
Use **Add instrument** on the Song page to create another instrument. To set
song speed within a track, use the AHX `Fxx` speed command.

## MIDI

Start SolarOS's MIDI worker on the configured MIDI bus, for example
`job start midi midi0`, and connect a controller to that bus. AHX accepts
notes from all MIDI channels in the range 24–83 (C-1 through B-5).

- **Tracks** writes each Note On to the selected lane with the current
  instrument and advances one row. Enter notes with the transport stopped.
  AHX steps store pitch and instrument, so MIDI release and velocity do not
  add track data.
- **Instrument** auditions the selected instrument at the incoming pitch and
  velocity. Note Off releases the matching audition. Audition is monophonic
  and observes the instrument's performance list and envelope.

HivelyTracker's AHX replayer by Pete Gordon is included under the
[BSD 3-Clause License](replay/LICENSE). The source is from
[HivelyTracker at f393ca7](https://github.com/pete-gordon/hivelytracker/tree/f393ca7c6416f00bcb574b334a7e8b57dcb19eb2/Replayer_Windows),
adapted for AHX modules, SolarOS PCM output, and its on-device C compiler.
