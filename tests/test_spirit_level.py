from pathlib import Path
import shutil
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]
LUA = shutil.which("lua5.4") or shutil.which("lua")


@unittest.skipUnless(LUA, "needs a Lua 5.4 interpreter")
class SpiritLevelTest(unittest.TestCase):
    def test_level_in_every_position(self) -> None:
        result = subprocess.run(
            [LUA, str(ROOT / "tests" / "spirit_level_test.lua"),
             str(ROOT / "apps" / "spirit-level" / "level.lua")],
            capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == "__main__":
    unittest.main()
