"""An offline, full-screen picture frame for a folder of photos."""

import sys

import solaros
from solaros import gfx


EXTENSIONS = (".jpg", ".jpeg", ".png", ".gif", ".webp")
MAX_PHOTOS = 512
USAGE = "Usage: photo-album DIRECTORY [--seconds SECONDS] (default: 10)"


def arguments(values):
    directory = None
    seconds = 10.0
    index = 0
    while index < len(values):
        value = values[index]
        if value in ("-h", "--help"):
            return None
        if value == "--seconds":
            index += 1
            if index == len(values):
                raise ValueError("--seconds needs a positive number")
            seconds = float(values[index])
        elif value.startswith("-") or directory is not None:
            raise ValueError(USAGE)
        else:
            directory = value
        index += 1
    if not directory:
        raise ValueError(USAGE)
    # The comparison also rejects NaN; int() rejects infinity.
    if not seconds > 0:
        raise ValueError("--seconds must be a positive, finite number")
    duration = int(seconds * 1000)
    if duration < 1:
        raise ValueError("--seconds must be at least 0.001")
    return directory.rstrip("/") or "/", duration


def photos_in(directory):
    if not solaros.storage.stat(directory)["is_dir"]:
        raise ValueError("Not a directory: " + directory)
    photos = []
    cursor = None
    while not solaros.should_exit():
        page = solaros.storage.scandir(directory, cursor, 32)
        for entry in page["entries"]:
            name = entry["name"]
            if entry["is_file"] and not name.startswith(".") and name.lower().endswith(EXTENSIONS):
                if len(photos) == MAX_PHOTOS:
                    raise ValueError("Too many photos; split this folder into albums of up to 512")
                photos.append(name)
        cursor = page["next_cursor"]
        if cursor is None:
            photos.sort(key=lambda name: (name.lower(), name))
            return photos
        solaros.time.sleep_ms(1)
    return []


def draw_photo(picture, name, index, count, size, show_info, paused):
    width, height = size
    footer = 32 if (show_info or paused) and height >= 64 else 0
    source_w, source_h = solaros.image.size(picture)
    available_h = height - footer
    # Integer arithmetic preserves the aspect ratio without a pixel buffer.
    draw_w = min(width, max(1, available_h * source_w // source_h))
    draw_h = min(available_h, max(1, width * source_h // source_w))
    gfx.clear(gfx.WHITE)
    solaros.image.draw(picture, (width - draw_w) // 2,
                       (available_h - draw_h) // 2, draw_w, draw_h)
    if footer:
        gfx.color(gfx.BLACK)
        gfx.font(gfx.FONT_MONO_12)
        columns = max(1, (width - 8) // 8)
        title = "%d/%d %s%s" % (index + 1, count, "Paused | " if paused else "", name)
        gfx.text(4, height - 18, title[:columns])
        gfx.text(4, height - 4, "<> photo  Space pause  I info  Q exit"[:columns])
    gfx.present()


def play(directory, photos, duration):
    picture = None
    index = 0
    paused = False
    show_info = False
    dirty = True
    size = None
    deadline = None
    paused_at = None
    gfx.begin()
    try:
        while not solaros.should_exit():
            if picture is None:
                # Remove failures from this run so a broken album cannot spin.
                try:
                    picture = solaros.image.open(directory.rstrip("/") + "/" + photos[index])
                except (OSError, ValueError, MemoryError) as error:
                    print("Skipping", photos[index], "-", error)
                    photos.pop(index)
                    if not photos:
                        raise ValueError("No readable photos in " + directory)
                    index %= len(photos)
                    solaros.time.sleep_ms(1)
                    continue
                dirty = True
                deadline = None

            current_size = gfx.size()
            if dirty or current_size != size:
                draw_photo(picture, photos[index], index, len(photos),
                           current_size, show_info, paused)
                size = current_size
                dirty = False
            if deadline is None:
                deadline = solaros.time.uptime_ms() + duration
                if paused:
                    paused_at = solaros.time.uptime_ms()

            now = solaros.time.uptime_ms()
            wait = 250 if paused else min(250, max(1, deadline - now))
            key = gfx.getch(wait)
            now = solaros.time.uptime_ms()
            if key in (gfx.KEY_ESCAPE, ord("q"), ord("Q")):
                return
            if key == ord(" "):
                paused = not paused
                if paused:
                    paused_at = now
                else:
                    deadline += now - paused_at
                dirty = True
            elif key in (ord("i"), ord("I")):
                show_info = not show_info
                dirty = True

            direction = 0
            if key in (gfx.KEY_LEFT, gfx.KEY_UP):
                direction = -1
            elif key in (gfx.KEY_RIGHT, gfx.KEY_DOWN, 10, 13):
                direction = 1
            elif not paused and now >= deadline:
                direction = 1
            if direction:
                if len(photos) > 1:
                    solaros.image.close(picture)
                    picture = None
                    index = (index + direction) % len(photos)
                else:
                    # A single photo stays on screen without repeated refreshes.
                    deadline = now + duration
                    if paused:
                        paused_at = now
    finally:
        try:
            if picture is not None:
                solaros.image.close(picture)
        finally:
            gfx.end()


def main():
    try:
        options = arguments(sys.argv[1:])
        if options is None:
            print(USAGE)
            print("Left/Up: previous; Right/Down/Enter: next; Space: pause")
            print("I: photo details; Q/Escape: exit. Photos loop in filename order.")
            return
        image = getattr(solaros, "image", None)
        if image is None or not all(hasattr(image, name) for name in ("open", "size", "draw", "close")):
            print("Photo Album needs SolarOS 4.13.9+ with Python and media.image.")
            return
        directory, duration = options
        photos = photos_in(directory)
        if solaros.should_exit():
            return
        if not photos:
            print("No photos in", directory, "(JPEG, PNG, GIF, WebP; no subfolders).")
            return
        play(directory, photos, duration)
    except (OSError, ValueError, OverflowError, MemoryError) as error:
        print("Photo Album:", error)


if __name__ == "__main__":
    main()
