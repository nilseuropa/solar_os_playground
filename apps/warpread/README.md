# Warpread

Warpread is a Rapid Serial Visual Presentation (RSVP) reader. Words appear in
sequence at an adjustable words-per-minute rate. An underlined recognition
letter stays at 37.5% of the display width, left of center. For left-to-right words Warpread
approximates the recognition point at one third of the letter sequence, ignoring
punctuation and counting UTF-8 characters. It uses SolarOS's `media.document`
service for plain text (`.txt`,
`.text`), Markdown (`.md`, `.markdown`), HTML (`.html`, `.htm`, `.xhtml`) and
EPUB (`.epub`). EPUB books are read in spine order, one chapter at a time.
Images and formatting are omitted from the word stream.

```text
playground install warpread
playground run warpread
playground run warpread --file /sdcard/books/example.epub
```

Launching without a path opens a file browser. A positional path is also
accepted. Reading starts paused on the first word so you can set your speed.

| Key | Action |
| --- | --- |
| Up / Down | Increase / decrease speed by 25 WPM (100–1000 WPM) |
| Space | Start, pause or resume reading |
| Esc / Q | Exit |

The initial speed is 300 WPM. On firmware with scalable graphics text, the reader
chooses one large bold font for the display, reserving room for a twelve-letter
word around the fixed recognition point. The font size and baseline stay fixed
throughout reading. Older graphics APIs select from built-in sizes 8 to 24 pixels.
Long words that exceed the available width are presented in consecutive fragments
at the same font size. The header shows playback status and speed,
and the footer shows progress through the document or EPUB chapter.

Requires a graphics-capable SolarOS device with PSRAM, the `cc` compiler with
the SolarOS 5.1.0 SDK, and the `media.document` package with EPUB support.
The file picker uses `service.storage-browser` when available. Documents are
subject to the existing SolarOS document and EPUB size limits.
