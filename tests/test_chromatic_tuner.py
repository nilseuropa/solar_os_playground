from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


TESTS = Path(__file__).resolve().parent
TUNER = TESTS.parent / "apps/chromatic-tuner"


class ChromaticTunerTest(unittest.TestCase):
    @unittest.skipUnless(shutil.which("cc"), "requires a C compiler")
    def test_native_pitch(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / "test-chromatic-tuner"
            subprocess.run(
                ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(TUNER),
                 str(TESTS / "chromatic_tuner_test.c"), str(TUNER / "pitch.c"),
                 "-lm", "-o", str(binary)],
                check=True,
                timeout=20,
            )
            subprocess.run([str(binary)], check=True, timeout=20)
