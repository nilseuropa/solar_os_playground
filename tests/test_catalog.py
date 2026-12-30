from __future__ import annotations

import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import build_catalog


ROOT = Path(__file__).resolve().parents[1]


class CatalogTest(unittest.TestCase):
    def test_generated_catalog_is_current(self) -> None:
        subprocess.run(
            [sys.executable, "scripts/build_catalog.py", "--check"],
            cwd=ROOT,
            check=True,
        )

    def test_livescript_catalog_keeps_legacy_apps_compatible(self) -> None:
        legacy = json.loads((ROOT / "dist/catalog.json").read_text())
        extended = json.loads((ROOT / "dist/catalog-v2.json").read_text())
        self.assertEqual(legacy["schema_version"], 1)
        self.assertEqual(extended["schema_version"], 2)
        self.assertEqual(legacy["apps"], [
            app for app in extended["apps"] if app["runtime"] != "livescript"
        ])
        scripts = [app for app in extended["apps"] if app["runtime"] == "livescript"]
        self.assertTrue(scripts)
        for app in scripts:
            with self.subTest(app=app["id"]):
                self.assertTrue(app["entry"].endswith(".sc"))
                archive = ROOT / "dist" / app["archive"]
                data = archive.read_bytes()
                self.assertEqual(app["size"], len(data))
                self.assertEqual(app["sha256"], hashlib.sha256(data).hexdigest())

    def test_packages_contain_declared_entries(self) -> None:
        catalog = json.loads((ROOT / "dist/catalog-v3.json").read_text())
        for app in catalog["apps"]:
            archive = ROOT / "dist" / app["archive"]
            with zipfile.ZipFile(archive) as package:
                self.assertIn("manifest.json", package.namelist())
                if app["runtime"] == "c":
                    self.assertIn("cc.toml", package.namelist())
                    self.assertNotIn(app["entry"], package.namelist())
                else:
                    self.assertIn(app["entry"], package.namelist())

    def test_c_catalog_and_source_package(self) -> None:
        v2 = json.loads((ROOT / "dist/catalog-v2.json").read_text())
        v3 = json.loads((ROOT / "dist/catalog-v3.json").read_text())
        self.assertEqual(v3["schema_version"], 3)
        self.assertEqual(v2["apps"], [app for app in v3["apps"] if app["runtime"] != "c"])
        app = next(app for app in v3["apps"] if app["id"] == "hello-c")
        with zipfile.ZipFile(ROOT / "dist" / app["archive"]) as package:
            self.assertIn("main.c", package.namelist())
            self.assertIn("greeting.c", package.namelist())
            self.assertFalse(any(name.endswith(".elf") for name in package.namelist()))

    def test_c_project_rejects_mismatched_entry_and_prebuilt_output(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary)
            (directory / "cc.toml").write_text('sources = ["main.c"]\noutput = "a.elf"\n')
            (directory / "main.c").write_text("int main(void) { return 0; }\n")
            with self.assertRaisesRegex(ValueError, "entry must match"):
                build_catalog.validate_c_project(directory, "other.elf")
            build_catalog.validate_c_project(directory, "a.elf")
            (directory / "a.elf").write_bytes(b"\x7fELF")
            with self.assertRaisesRegex(ValueError, "remove compiled output"):
                build_catalog.write_package(directory, {"runtime": "c"}, directory / "app.sopkg")

    def test_livescript_package_rejects_compiled_script(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary)
            for magic in (b"SCP1", b"SCP4", b"SC31"):
                with self.subTest(magic=magic):
                    (directory / "hello.bin").write_bytes(magic + b"\x00" * 4)
                    with self.assertRaisesRegex(ValueError, "remove compiled LiveScript"):
                        build_catalog.write_package(directory, {"runtime": "livescript"}, directory / "app.sopkg")

    def test_packages_have_platform_independent_metadata(self) -> None:
        catalog = json.loads((ROOT / "dist/catalog-v2.json").read_text())
        for app in catalog["apps"]:
            archive = ROOT / "dist" / app["archive"]
            with zipfile.ZipFile(archive) as package:
                for info in package.infolist():
                    self.assertEqual(info.create_system, 3)
                    self.assertEqual(info.date_time, (2020, 1, 1, 0, 0, 0))

    def test_packages_contain_canonical_source_bytes(self) -> None:
        catalog = json.loads((ROOT / "dist/catalog-v2.json").read_text())
        for app in catalog["apps"]:
            app_directory = ROOT / "apps" / app["id"]
            source_files = sorted(
                path
                for path in app_directory.rglob("*")
                if path.is_file() and path.name != "manifest.json"
            )
            archive = ROOT / "dist" / app["archive"]
            with zipfile.ZipFile(archive) as package:
                packaged_files = set(package.namelist()) - {"manifest.json"}
                expected_files = {
                    path.relative_to(app_directory).as_posix()
                    for path in source_files
                }
                self.assertEqual(packaged_files, expected_files)
                for source in source_files:
                    relative = source.relative_to(app_directory).as_posix()
                    self.assertEqual(
                        package.read(relative),
                        build_catalog.package_file_bytes(source),
                    )

    def test_package_output_is_independent_of_text_line_endings(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            app = root / "app"
            app.mkdir()
            source = app / "main.py"
            lf_package = root / "lf.sopkg"
            crlf_package = root / "crlf.sopkg"

            source.write_bytes(b"print('one')\nprint('two')\n")
            build_catalog.write_package(app, {}, lf_package)
            source.write_bytes(b"print('one')\r\nprint('two')\r\n")
            build_catalog.write_package(app, {}, crlf_package)

            self.assertEqual(lf_package.read_bytes(), crlf_package.read_bytes())

    def test_package_output_preserves_binary_assets(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            app = root / "app"
            app.mkdir()
            payload = b"\x89PNG\r\n\x1a\nbinary\r\ndata"
            (app / "image.bin").write_bytes(payload)
            package_path = root / "binary.sopkg"

            build_catalog.write_package(app, {}, package_path)

            with zipfile.ZipFile(package_path) as package:
                self.assertEqual(package.read("image.bin"), payload)


if __name__ == "__main__":
    unittest.main()
