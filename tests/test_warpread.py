from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
FIRMWARE = Path(os.environ.get("SOLAROS_FIRMWARE", ROOT.parent / "solar_os"))


class WarpreadTest(unittest.TestCase):
    @unittest.skipUnless(
        shutil.which("cc") and (FIRMWARE / "include/solar_os_native_document_abi.h").is_file(),
        "SolarOS SDK and a host C compiler are required",
    )
    def test_native_reader(self):
        if "load_epub_chapter" not in (FIRMWARE / "include/solar_os_native_document_abi.h").read_text():
            self.skipTest("requires SolarOS SDK with EPUB support")
        with tempfile.TemporaryDirectory() as work:
            executable = Path(work) / "warpread-test"
            subprocess.run([
                "cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                "-I", str(FIRMWARE / "include"), str(ROOT / "tests/warpread_test.c"),
                "-o", str(executable),
            ], check=True, timeout=20)
            subprocess.run([str(executable)], check=True, timeout=20)
