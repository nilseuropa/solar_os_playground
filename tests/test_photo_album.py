"""Slideshow timing, directory selection, and native image ownership."""

import importlib.util
from pathlib import Path
from types import SimpleNamespace
import unittest
from unittest import mock


ROOT = Path(__file__).resolve().parents[1]


class PhotoAlbumTest(unittest.TestCase):
    def setUp(self):
        self.now = 0
        self.events = []
        self.opened = []
        self.closed = []
        self.bad = set()
        self.active = set()
        self.stopped = False
        self.gfx = mock.Mock(KEY_ESCAPE=27, KEY_UP=128, KEY_DOWN=129,
                             KEY_LEFT=130, KEY_RIGHT=131)
        self.gfx.size.return_value = (624, 468)
        self.gfx.getch.side_effect = self.getch
        self.image = mock.Mock()
        self.image.open.side_effect = self.open_image
        self.image.close.side_effect = self.close_image
        self.image.size.return_value = (800, 400)
        self.storage = mock.Mock()
        self.storage.stat.return_value = {"is_dir": True}
        self.solaros = SimpleNamespace(
            gfx=self.gfx, image=self.image, storage=self.storage,
            should_exit=lambda: self.stopped,
            time=SimpleNamespace(uptime_ms=lambda: self.now, sleep_ms=self.sleep))
        spec = importlib.util.spec_from_file_location(
            "photo_album", ROOT / "apps/photo-album/album.py")
        self.album = importlib.util.module_from_spec(spec)
        with mock.patch.dict("sys.modules", {"solaros": self.solaros}):
            spec.loader.exec_module(self.album)

    def sleep(self, milliseconds):
        self.now += milliseconds

    def getch(self, timeout):
        if self.events and self.events[0][0] <= self.now + timeout:
            self.now, action = self.events.pop(0)
            return action() if callable(action) else action
        self.now += timeout
        if self.now > 60000:
            self.fail("slideshow failed to exit")
        return None

    def open_image(self, path):
        self.opened.append((self.now, path))
        if path in self.bad:
            raise OSError("unreadable image")
        self.assertFalse(self.active, "previous image must close before decoding")
        self.active.add(path)
        return path

    def close_image(self, handle):
        self.active.remove(handle)
        self.closed.append(handle)

    def play(self, names, duration=10000):
        self.album.play("/photos", list(names), duration)
        self.assertFalse(self.active)
        self.gfx.end.assert_called_once()

    def test_arguments_default_custom_and_invalid(self):
        self.assertEqual(self.album.arguments(["/sdcard/photos/"]), ("/sdcard/photos", 10000))
        self.assertEqual(self.album.arguments(["--seconds", "2.5", "/"]), ("/", 2500))
        self.assertIsNone(self.album.arguments(["--help"]))
        for values in ([], ["/photos", "extra"], ["/photos", "--seconds"],
                       ["/photos", "--unknown"], *(["/photos", "--seconds", s]
                       for s in ("0", "-1", "nan", "inf", "0.0001", "invalid"))):
            with self.subTest(values=values), self.assertRaises((ValueError, OverflowError)):
                self.album.arguments(values)

    def test_scan_pages_filters_files_and_sorts_without_case(self):
        def entry(name, file=True):
            return {"name": name, "is_file": file}
        self.storage.scandir.side_effect = [
            {"entries": [entry("z.JPG"), entry("folder.png", False),
                         entry("note.txt"), entry(".hidden.jpg")], "next_cursor": 4},
            {"entries": [entry("a.webp"), entry("B.png")], "next_cursor": None}]
        self.assertEqual(self.album.photos_in("/photos"), ["a.webp", "B.png", "z.JPG"])
        self.assertEqual(self.storage.scandir.call_args_list,
                         [mock.call("/photos", None, 32), mock.call("/photos", 4, 32)])

    def test_scan_limit_is_explicit(self):
        self.storage.scandir.return_value = {
            "entries": [{"name": "%d.jpg" % n, "is_file": True} for n in range(513)],
            "next_cursor": None}
        with self.assertRaisesRegex(ValueError, "Too many photos"):
            self.album.photos_in("/photos")

    def test_default_interval_loops_and_releases_each_image(self):
        self.events = [(20100, ord("q"))]
        self.play(["a.jpg", "b.png"])
        self.assertEqual(self.opened, [(0, "/photos/a.jpg"),
                                      (10000, "/photos/b.png"), (20000, "/photos/a.jpg")])
        self.assertEqual(len(self.closed), 3)

    def test_custom_interval(self):
        self.events = [(5100, 27)]
        self.play(["a.jpg", "b.jpg"], 2500)
        self.assertEqual([time for time, _ in self.opened], [0, 2500, 5000])

    def test_pause_preserves_remaining_time_and_navigation_wraps(self):
        self.events = [(3000, ord(" ")), (13000, ord(" ")), (20100, 130),
                       (20200, 131), (20300, ord("q"))]
        self.play(["a.jpg", "b.jpg"])
        self.assertEqual(self.opened, [(0, "/photos/a.jpg"), (20000, "/photos/b.jpg"),
                                      (20100, "/photos/a.jpg"), (20200, "/photos/b.jpg")])

    def test_rotation_redraws_without_decoding_or_restarting_timer(self):
        def rotate():
            self.gfx.size.return_value = (468, 624)
        self.events = [(5000, rotate), (10100, ord("q"))]
        self.play(["a.jpg", "b.jpg"])
        self.assertEqual([time for time, _ in self.opened], [0, 10000])
        self.assertEqual(self.gfx.present.call_count, 3)
        for call in self.image.draw.call_args_list:
            _, x, y, width, height = call.args
            self.assertGreaterEqual(x, 0)
            self.assertGreaterEqual(y, 0)
            self.assertLessEqual(abs(width - height * 2), 1)

    def test_single_photo_does_not_refresh_each_interval(self):
        self.events = [(30100, ord("q"))]
        self.play(["a.jpg"])
        self.assertEqual(len(self.opened), 1)
        self.gfx.present.assert_called_once()

    def test_corrupt_files_are_removed_and_all_corrupt_exits(self):
        self.bad = {"/photos/bad.jpg"}
        self.events = [(21000, ord("q"))]
        with mock.patch("builtins.print"):
            self.play(["bad.jpg", "good.png"])
        self.assertEqual([path for _, path in self.opened],
                         ["/photos/bad.jpg", "/photos/good.png"])
        self.gfx.end.reset_mock()
        self.bad = {"/photos/bad.jpg", "/photos/also-bad.png"}
        with mock.patch("builtins.print"), self.assertRaisesRegex(ValueError, "No readable"):
            self.album.play("/photos", ["bad.jpg", "also-bad.png"], 10000)
        self.assertFalse(self.active)
        self.gfx.end.assert_called_once()

    def test_draw_exception_and_interruption_release_ownership(self):
        self.image.draw.side_effect = RuntimeError("display failure")
        with self.assertRaisesRegex(RuntimeError, "display failure"):
            self.play(["a.jpg"])
        self.assertFalse(self.active)
        self.gfx.end.assert_called_once()
        self.gfx.end.reset_mock()
        self.image.draw.side_effect = None
        self.events = [(500, lambda: setattr(self, "stopped", True))]
        self.play(["a.jpg"])


if __name__ == "__main__":
    unittest.main()
