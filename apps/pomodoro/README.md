# Pomodoro

A simple offline focus timer for SolarOS. The circular countdown shows the
remaining time, and four session markers track progress toward a long break.
On smaller displays, the timer uses a compact countdown and progress bar.

Start a 25-minute focus session, take a 5-minute break, and repeat. After four
completed focus sessions, take a 15-minute long break. When an interval ends,
the next interval is ready to start. A completion message appears and a short
tone plays on devices with available audio output.

Run from the Playground on a display session:

```text
playground run pomodoro
```

| Touch control | Keyboard | Action |
| --- | --- | --- |
| Start / Pause / Resume | Space or Enter | Toggle the countdown |
| Reset | R | Restore the current interval's full duration |
| Skip | N | Advance to the next interval |
| Exit | Q or Esc | Return to the shell |

Skipped focus sessions do not count toward the long break. A new cycle begins
after the long break. Progress is kept for the current foreground app session.
The timer uses system uptime, so changes to the wall clock do not affect it.

Requires SolarOS 4.9.1 or later with Python and graphics. Touch and audio are
optional. Keyboard operation works without either.
