"""Check the C-only package and exercise the client against the native JSON ABI."""

import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import tomllib
import unittest
import zipfile


ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "apps" / "cyberspace"
FIRMWARE = Path(os.environ.get("SOLAROS_FIRMWARE", ROOT.parent / "solar_os"))
IDF = Path(os.environ.get("IDF_PATH", Path.home() / ".platformio/packages/framework-espidf"))
CJSON = Path(os.environ.get("CJSON_DIR", IDF / "components/json/cJSON"))


class CyberspaceTest(unittest.TestCase):
    def test_c_only_source_package(self):
        manifest = json.loads((APP / "manifest.json").read_text())
        project = tomllib.loads((APP / "cc.toml").read_text())
        catalog = json.loads((ROOT / "dist/catalog-v3.json").read_text())
        matches = [app for app in catalog["apps"] if app["id"] == "cyberspace"]
        self.assertEqual(len(matches), 1)
        self.assertEqual(manifest["runtime"], "c")
        self.assertEqual(manifest["entry"], project["output"])
        for name in ("catalog.json", "catalog-v2.json"):
            legacy = json.loads((ROOT / "dist" / name).read_text())
            self.assertNotIn("cyberspace", {entry["id"] for entry in legacy["apps"]})
        with zipfile.ZipFile(ROOT / "dist" / matches[0]["archive"]) as package:
            self.assertTrue(set(project["sources"]) <= set(package.namelist()))
            self.assertFalse(any(name.endswith((".py", ".elf")) for name in package.namelist()))
            self.assertLessEqual(sum(len(package.read(name)) for name in project["sources"]), 65536)
            for name in package.namelist():
                if name.endswith((".h", ".inc")):
                    self.assertLessEqual(len(package.read(name)), 32768)

    @unittest.skipUnless(
        shutil.which("cc") and (FIRMWARE / "tests/host/compat.h").is_file()
        and (CJSON / "cJSON.c").is_file(),
        "SolarOS checkout, host C compiler and cJSON source required",
    )
    def test_native_client(self):
        with tempfile.TemporaryDirectory() as work:
            exe = Path(work) / "cyberspace"
            host = FIRMWARE / "tests/host"
            sources = FIRMWARE / "src/services"
            subprocess.run(
                ["cc", "-std=c11", "-D_GNU_SOURCE", "-Wall", "-Wextra", "-Werror",
                 "-fsanitize=address,undefined", "-fno-pie", "-no-pie", "-pthread",
                 "-include", str(host / "compat.h"),
                 *(f"-I{path}" for path in (host / "native_abi_stubs", host,
                   FIRMWARE / "include", FIRMWARE / "src", sources, CJSON, APP)),
                 str(ROOT / "tests/cyberspace_test.c"),
                 *(str(APP / name) for name in ("client.c", "screens.c", "tui.c")),
                 *(str(sources / name) for name in ("solar_os_json.c", "solar_os_json_scan.c",
                                                    "solar_os_native_json.c")),
                 str(CJSON / "cJSON.c"), "-lm", "-o", str(exe)],
                check=True,
            )
            subprocess.run([str(exe)], check=True, timeout=20)
