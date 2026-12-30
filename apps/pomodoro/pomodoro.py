"""A display-friendly Pomodoro timer for SolarOS."""

import math

import solaros
from solaros import gfx


PHASES = ("Focus", "Short break", "Long break")
DURATIONS = (25 * 60 * 1000, 5 * 60 * 1000, 15 * 60 * 1000)
FOCUS, SHORT, LONG = range(3)
RING_STEPS = 48


class Timer:
    def __init__(self):
        self.phase = FOCUS
        self.completed = 0
        self.notice = ""
        self.reset()

    def reset(self):
        self.remaining = DURATIONS[self.phase]
        self.deadline = None
        self.notice = ""

    def advance(self, finished):
        previous = self.phase
        if previous == FOCUS:
            if finished:
                self.completed += 1
            self.phase = LONG if self.completed == 4 else SHORT
        else:
            if previous == LONG:
                self.completed = 0
            self.phase = FOCUS
        self.reset()
        if finished:
            self.notice = "Focus done" if previous == FOCUS else "Break done"

    def update(self, now):
        if self.deadline is None:
            return False
        self.remaining = max(0, self.deadline - now)
        if self.remaining == 0:
            self.advance(True)
            return True
        return False

    def toggle(self, now):
        if self.deadline is None:
            self.notice = ""
            self.deadline = now + self.remaining
        else:
            self.remaining = max(0, self.deadline - now)
            self.deadline = None

    def status(self):
        if self.deadline is not None:
            return "Running"
        if self.notice:
            return self.notice
        return "Ready" if self.remaining == DURATIONS[self.phase] else "Paused"

    def button_text(self):
        if self.deadline is not None:
            return "Pause"
        return "Resume" if self.remaining < DURATIONS[self.phase] else "Start"

    def seconds(self):
        return (self.remaining + 999) // 1000

    def elapsed_steps(self, steps):
        duration = DURATIONS[self.phase]
        return (duration - self.remaining) * steps // duration


# Seven-segment digits use filled rectangles instead of a large font or image.
SEGMENTS = ("abcdef", "bc", "abdeg", "abcdg", "bcfg", "acdfg",
            "acdefg", "abc", "abcdefg", "abcdfg")
SEGMENT_RECTS = ((1, 0, 3, 1), (4, 1, 1, 3), (4, 5, 1, 3),
                 (1, 8, 3, 1), (0, 5, 1, 3), (0, 1, 1, 3), (1, 4, 3, 1))


def centered(text, center, baseline, size=12, bold=False):
    # The built-in SolarOS faces are fixed-width, with advance size / 2.
    fonts = (gfx.FONT_MONO_12, gfx.FONT_MONO_14, gfx.FONT_MONO_20)
    if bold:
        fonts = (gfx.FONT_BOLD_12, gfx.FONT_BOLD_14, gfx.FONT_BOLD_20)
    gfx.font(fonts[(12, 14, 20).index(size)])
    gfx.text(center - len(text) * (size // 2) // 2, baseline, text)


def draw_number(cx, cy, unit, seconds):
    x = cx - 25 * unit // 2
    y = cy - 9 * unit // 2
    gfx.color(gfx.WHITE)
    gfx.fill_rect(x, y, 25 * unit, 9 * unit)
    gfx.color(gfx.BLACK)
    text = "%02d:%02d" % (seconds // 60, seconds % 60)
    for char in text:
        if char == ":":
            gfx.fill_rect(x, y + 2 * unit, unit, unit)
            gfx.fill_rect(x, y + 6 * unit, unit, unit)
            x += 2 * unit
            continue
        for segment in SEGMENTS[int(char)]:
            dx, dy, width, height = SEGMENT_RECTS[ord(segment) - ord("a")]
            gfx.fill_rect(x + dx * unit, y + dy * unit, width * unit, height * unit)
        x += 6 * unit


class View:
    def __init__(self, width, height):
        self.width = width
        self.height = height
        self.buttons = []
        self.margin = max(4, min(14, min(width, height) // 24))
        self.wide = width >= 240 and height >= 160 and width * 3 >= height * 4
        self.dial = self.wide or (width >= 160 and height >= 250)
        self.tiny = height < 60 or width < 108
        self.dots = []
        self.last_seconds = None
        self.last_progress = None

    def button(self, action, text, x, y, width, height, primary=False):
        gfx.color(gfx.BLACK)
        if primary:
            gfx.fill_rect(x, y, width, height)
            gfx.color(gfx.WHITE)
        else:
            gfx.rect(x, y, width, height)
        size = 14 if height >= 26 and len(text) * 7 + 4 <= width else 12
        centered(text, x + width // 2, y + (height + size // 2) // 2,
                 size, primary)
        self.buttons.append((action, x, y, width, height))

    def hit(self, x, y):
        for action, bx, by, bw, bh in self.buttons:
            if bx <= x < bx + bw and by <= y < by + bh:
                return action
        return None

    def draw_header(self):
        m = self.margin
        gfx.color(gfx.BLACK)
        gfx.font(gfx.FONT_BOLD_20)
        gfx.text(m, m + 16, "Pomodoro")
        self.button("quit", "Exit", self.width - m - 42, m, 42, 22)
        gfx.color(gfx.BLACK)
        gfx.line(m, m + 30, self.width - m - 1, m + 30)

    def draw_dial(self, timer, cx, cy, radius):
        self.cx, self.cy = cx, cy
        self.unit = max(1, radius * 3 // 50)
        dot_radius = max(2, radius // 25)
        self.dots = []
        for i in range(RING_STEPS):
            angle = 2 * math.pi * i / RING_STEPS
            x = cx + int(math.sin(angle) * radius)
            y = cy - int(math.cos(angle) * radius)
            self.dots.append((x, y, dot_radius))
        gfx.color(gfx.BLACK)
        font_size = 20 if radius >= 90 else 14
        centered(PHASES[timer.phase], cx, cy - 5 * self.unit - 8, font_size, True)
        centered(timer.status(), cx, cy + 5 * self.unit + 16, 12, bool(timer.notice))

    def draw_panel(self, timer, x, y, width, height):
        center = x + width // 2
        gfx.color(gfx.BLACK)
        for i in range(4):
            dx = center + (i * 2 - 3) * 9
            if i < timer.completed:
                gfx.fill_circle(dx, y + 7, 5)
            else:
                gfx.circle(dx, y + 7, 5)
        centered("%d / 4 complete" % timer.completed, center, y + 25)
        button_height = (height - 38) // 2
        toggle = timer.button_text()
        if width >= (len(toggle) + 8) * 7 + 4:
            toggle += " [Space]"
        self.button("toggle", toggle, x, y + 32, width, button_height, True)
        half = (width - 4) // 2
        second_y = y + 38 + button_height
        self.button("reset", "Reset [R]" if half >= 58 else "Reset",
                    x, second_y, half, button_height)
        self.button("skip", "Skip [N]" if half >= 52 else "Skip",
                    x + half + 4, second_y, width - half - 4, button_height)

    def draw_large(self, timer):
        w, h, m = self.width, self.height, self.margin
        self.draw_header()
        top = m + 34
        body = h - m - top
        if self.wide:
            left = min(w * 58 // 100, body + 2 * m)
            radius = min(left - 2 * m, body) // 2 - 5
            self.draw_dial(timer, left // 2, top + body // 2, radius)
            panel_height = min(112, body)
            self.draw_panel(timer, left + m, top + (body - panel_height) // 2,
                            w - left - 2 * m, panel_height)
        else:
            panel_height = 96
            dial_height = body - panel_height - 4
            radius = min(w - 2 * m, dial_height) // 2 - 5
            self.draw_dial(timer, w // 2, top + dial_height // 2, radius)
            panel_width = min(w - 2 * m, 260)
            self.draw_panel(timer, (w - panel_width) // 2, h - m - panel_height,
                            panel_width, panel_height)

    def draw_compact(self, timer):
        w, h, m = self.width, self.height, self.margin
        if self.tiny:
            self.cx, self.cy = w // 2, 6
            self.unit = 0
            self.bar = None
            gfx.color(gfx.BLACK)
            gfx.font(gfx.FONT_BOLD_12)
            phase = ("Focus", "Break", "Long")[timer.phase]
            if timer.notice:
                phase += "!"
            gfx.text(2, 10, phase)
            toggle = "Hold" if timer.deadline is not None else "Go"
            labels = (("toggle", toggle), ("reset", "Rst"),
                      ("skip", "Next"), ("quit", "Exit"))
            button_height = min(18, h - 13)
            for i, (action, label) in enumerate(labels):
                left, right = i * w // 4, (i + 1) * w // 4
                self.button(action, label[:max(1, (right - left - 2) // 6)], left,
                            h - button_height, right - left - 1, button_height, i == 0)
            return

        gfx.color(gfx.BLACK)
        gfx.font(gfx.FONT_BOLD_12)
        phase = PHASES[timer.phase]
        if timer.notice and h < 90:
            phase = ("Focus", "Break", "Long")[timer.phase] + " ready"
        elif len(phase) * 6 + 30 + 2 * m + 30 <= w:
            phase += " %d/4" % min(4, timer.completed + (timer.phase == FOCUS))
        gfx.text(m, m + 9, phase)
        self.button("quit", "Exit", w - m - 28, m, 28, 14)
        button_height = min(32, max(17, h // 5))
        button_y = h - m - button_height
        bar_y = button_y - 6
        self.bar = (m, bar_y, w - 2 * m, 4)
        number_top = m + 12
        number_bottom = bar_y - 1
        if h >= 90:
            gfx.color(gfx.BLACK)
            centered(timer.status(), w // 2, number_bottom - 1, 12, bool(timer.notice))
            number_bottom -= 13
        self.cx, self.cy = w // 2, (number_top + number_bottom) // 2
        self.unit = max(1, min((w - 2 * m) // 25, (number_bottom - number_top) // 9))
        gap = 3
        available = w - 2 * m - 2 * gap
        primary = max(36, available * 2 // 5)
        half = (available - primary) // 2
        self.button("toggle", timer.button_text(), m, button_y, primary, button_height, True)
        self.button("reset", "Reset" if half >= 32 else "Rst",
                    m + primary + gap, button_y, half, button_height)
        self.button("skip", "Skip", m + primary + half + 2 * gap, button_y,
                    available - primary - half, button_height)

    def draw(self, timer):
        self.buttons = []
        gfx.clear(gfx.WHITE)
        if self.dial:
            self.draw_large(timer)
        else:
            self.draw_compact(timer)
        self.last_seconds = None
        self.last_progress = None
        self.update(timer)

    def update(self, timer):
        seconds = timer.seconds()
        changed = seconds != self.last_seconds
        if changed:
            if self.tiny:
                x = self.width - 33
                gfx.color(gfx.WHITE)
                gfx.fill_rect(x, 0, 33, 12)
                gfx.color(gfx.BLACK)
                gfx.font(gfx.FONT_BOLD_12)
                gfx.text(x, 10, "%02d:%02d" % (seconds // 60, seconds % 60))
            else:
                draw_number(self.cx, self.cy, self.unit, seconds)
            self.last_seconds = seconds

        if self.dial:
            count = timer.elapsed_steps(RING_STEPS)
            if count != self.last_progress:
                start = 0 if self.last_progress is None else self.last_progress
                end = RING_STEPS if self.last_progress is None else count
                for i in range(start, end):
                    x, y, r = self.dots[i]
                    gfx.color(gfx.WHITE)
                    gfx.fill_circle(x, y, r)
                    gfx.color(gfx.BLACK)
                    if i < count:
                        gfx.circle(x, y, r)
                    else:
                        gfx.fill_circle(x, y, r)
                self.last_progress = count
                changed = True
        elif self.bar is not None:
            x, y, w, h = self.bar
            count = timer.elapsed_steps(w - 2)
            if count != self.last_progress:
                gfx.color(gfx.WHITE)
                gfx.fill_rect(x, y, w, h)
                gfx.color(gfx.BLACK)
                gfx.rect(x, y, w, h)
                if count < w - 2:
                    gfx.fill_rect(x + 1 + count, y + 1, w - 2 - count, h - 2)
                self.last_progress = count
                changed = True
        if changed:
            gfx.present()


def key_action(key):
    if key in (32, 10, 13):
        return "toggle"
    if key in (ord("r"), ord("R")):
        return "reset"
    if key in (ord("n"), ord("N")):
        return "skip"
    if key in (ord("q"), ord("Q"), gfx.KEY_ESCAPE):
        return "quit"
    return None


def completion_sound(audio):
    tone = getattr(audio, "tone_async", None)
    if tone is not None:
        try:
            return tone(880, 200)
        except OSError:
            pass  # The visual notification also works without a speaker.
    return None


def cancel_sound(audio, request):
    if request is not None:
        try:
            audio.cancel(request)
        except OSError:
            pass  # The short tone may have already finished.


def main():
    clock = solaros.time
    device_input = getattr(solaros, "input", None)
    audio = getattr(solaros, "audio", None)
    sound_request = None
    timer = Timer()
    gfx.begin()
    try:
        if device_input is not None:
            device_input.clear()
        view = View(*gfx.size())
        view.draw(timer)
        while not solaros.should_exit():
            started = clock.uptime_ms()
            key = gfx.getch(100)
            action = key_action(key)
            if device_input is not None:
                event = device_input.read(0)
                if (action is None and event is not None and event.get("type") == "pointer"
                        and event.get("mode") == device_input.MODE_ABSOLUTE
                        and event.get("action") == device_input.ACTION_PRESS):
                    action = view.hit(event["x"], event["y"])
            if action == "quit":
                break

            now = clock.uptime_ms()
            finished = timer.update(now)
            # An input arriving at the deadline belongs to the interval that
            # just finished. Leave the new interval ready for deliberate start.
            if not finished:
                if action == "toggle":
                    timer.toggle(now)
                elif action == "reset":
                    timer.reset()
                elif action == "skip":
                    timer.advance(False)

            size = gfx.size()
            if size != (view.width, view.height):
                view = View(*size)
                view.draw(timer)
            elif finished or action is not None:
                view.draw(timer)
            else:
                view.update(timer)

            if finished:
                cancel_sound(audio, sound_request)
                sound_request = completion_sound(audio)
            # getch may return immediately on displays without a keyboard.
            wait = 100 - (clock.uptime_ms() - started)
            if wait > 0:
                clock.sleep_ms(wait)
    finally:
        try:
            cancel_sound(audio, sound_request)
        finally:
            gfx.end()


if __name__ == "__main__":
    main()
