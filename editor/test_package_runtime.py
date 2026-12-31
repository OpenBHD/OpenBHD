"""Regression checks for the Windows client shipped in both editor packages."""
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest import TestCase
from unittest.mock import patch
from zipfile import ZipFile

from editor import package


class WindowsRuntime(TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.native = self.root / "dist/native"
        self.native.mkdir(parents=True)
        self.exe = self.native / "BHD64.exe"
        self.exe.write_bytes(b"MZ\0KERNEL32.dll\0SDL3.DLL\0")
        self.files = {"SDL3.dll": b"test runtime", "SDL3-LICENSE.txt": b"test license"}
        for name, data in self.files.items():
            (self.native / name).write_bytes(data)
        for suffix in ("", ".exe"):
            for tool in ("editor/preview", "editor/benchmark", "editor/trace", "tools/mission_check"):
                path = self.root / "dist" / (tool + suffix)
                path.parent.mkdir(exist_ok=True)
                path.touch()
        settings = patch.multiple(package, ROOT=self.root, SHARED=("dist/native/BHD64.exe",))
        settings.start()
        self.addCleanup(settings.stop)

    def check_archives(self, with_sdl):
        for target in ("Windows", "Linux"):
            with self.subTest(target=target):
                package.package(self.root, target == "Windows")
                with ZipFile(self.root / f"BHD-Editor-{target}-x64.zip") as archive:
                    self.assertIsNone(archive.testzip())
                    prefix = "BHD-Editor/dist/native/"
                    self.assertEqual(archive.read(prefix + self.exe.name), self.exe.read_bytes())
                    for name, data in self.files.items():
                        if with_sdl:
                            self.assertEqual(archive.read(prefix + name), data)
                        else:
                            self.assertNotIn(prefix + name, archive.namelist())

    def test_vulkan(self):
        self.check_archives(True)

    def test_standalone_excludes_stale_runtime(self):
        self.exe.write_bytes(b"MZ\0KERNEL32.dll\0")
        self.check_archives(False)

    def test_missing_runtime_or_license(self):
        for name, data in self.files.items():
            path = self.native / name
            path.unlink()
            for windows in (True, False):
                with self.subTest(name=name, windows=windows):
                    with self.assertRaises(FileNotFoundError) as error:
                        package.package(self.root, windows)
                    self.assertIn(name, str(error.exception))
                    self.assertFalse(list(self.root.glob("*.zip")))
            path.write_bytes(data)
