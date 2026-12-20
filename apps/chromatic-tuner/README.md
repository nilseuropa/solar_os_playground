# Chromatic Tuner

Chromatic Tuner listens to the default SolarOS audio input and shows the
nearest equal-tempered note. Its horizontal needle covers -50 through +50
cents around that note. The center band marks the in-tune region.

Hold the sound source near the microphone and sustain one clear note at a
time. The single tuner face always shows its needle and signal meter, with a
large `--` until a note locks. A detected note adds its frequency, name and
octave, and cents. Larger displays also show pitch confidence and tuning
direction. Detection covers approximately 50 through 900 Hz and uses A4 = 440 Hz.

## Controls

- Left/Right, Down/Up, or `-`/`+` adjusts input sensitivity from 1x through 16x.
- Escape or `Q` exits.

The tuner starts at 8x input sensitivity. Reduce it if a loud instrument clips
the signal meter, or increase it for a quiet source. This bounded digital gain
works consistently across supported audio-input devices and does not change
the system microphone setting.

## Requirements

Chromatic Tuner requires SolarOS 4.19.4 or newer, an ESP32-S3 with PSRAM, a
graphics display, an audio input, and the SolarOS audio, streams, and DSP
services. Playground uses `cc` to build the app during installation. Run these
commands from a display shell.

```text
playground install chromatic-tuner
playground run chromatic-tuner
```

The tuner processes 4096 native PCM frames per update. It releases the audio
input when you exit or switch sessions and writes no recordings to storage.

Room noise, simultaneous notes, strong echoes, or a weak signal can prevent a
stable reading. For best results, play a single sustained note and mute other
strings or sound sources.
