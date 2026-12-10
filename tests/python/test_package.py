"""Regression checks for the two architecture slots and the final ZIP."""
import importlib.util
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch
from zipfile import ZipFile

script = Path(__file__).resolve().parents[2] / "scripts/package/artifact_contract.py"
spec = importlib.util.spec_from_file_location("artifact_contract", script)
artifact = importlib.util.module_from_spec(spec)
spec.loader.exec_module(artifact)


class PackageTest(unittest.TestCase):
    def test_shared_library_architectures(self):
        for bits, elf_class, elf_machine, pe_machine, pe_magic in [
            (32, 1, 3, 0x14c, 0x10b), (64, 2, 62, 0x8664, 0x20b)
        ]:
            elf = bytearray(64)
            elf[:7] = b"\x7fELF" + bytes([elf_class, 1, 1])
            struct.pack_into("<HH", elf, 16, 3, elf_machine)
            pe = bytearray(128)
            pe[:2] = b"MZ"
            struct.pack_into("<I", pe, 60, 64)
            pe[64:68] = b"PE\0\0"
            struct.pack_into("<H", pe, 68, pe_machine)
            struct.pack_into("<HH", pe, 86, 0x2000, pe_magic)
            for platform, data in [("linux", elf), ("windows", pe)]:
                with self.subTest(platform=platform, bits=bits):
                    artifact.check_binary(data, platform, bits)
                    with self.assertRaises(ValueError):
                        artifact.check_binary(data, platform, 96 - bits)
            struct.pack_into("<H", pe, 86, 0)
            with self.assertRaises(ValueError):
                artifact.check_binary(pe, "windows", bits)

    def test_rejects_extra_file_and_different_bytes_in_zip(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            source = root / "api.inc"
            source.write_bytes(b"public api")
            sources = {"api.inc": source}
            path = root / "release.zip"
            with ZipFile(path, "w") as archive:
                archive.write(source, "api.inc")
            artifact.verify_zip(path, sources)
            source.write_bytes(b"changed api")
            with self.assertRaisesRegex(ValueError, "content differs"):
                artifact.verify_zip(path, sources)
            with ZipFile(path, "a") as archive:
                archive.writestr("sdk.inc", b"private")
            with self.assertRaisesRegex(ValueError, "members"):
                artifact.verify_zip(path, sources)


class PackageContentsTest(unittest.TestCase):
    def test_rejects_incomplete_binary_headers(self):
        pe = bytearray(64)
        pe[:2] = b"MZ"
        struct.pack_into("<I", pe, 60, 60)
        for data in (b"", b"MZ", pe, b"X" * 64, b"\x7fELF"):
            for platform in ("linux", "windows"):
                with self.subTest(size=len(data), platform=platform), self.assertRaises(ValueError):
                    artifact.check_binary(data, platform, 32)

    def test_stage_verify_and_release(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            build = root / ".build/linux/sm1.12"
            build.mkdir(parents=True)
            receipt = build / "complete.json"
            with patch.object(artifact, "ROOT", root):
                receipt.write_text("{}")
                with self.assertRaisesRegex(ValueError, "receipt"):
                    artifact.payload("linux", "sm1.12")
                receipt.write_text(json.dumps({"platform": "linux", "sdk": "sm1.12"}))
                for source in artifact.SPEC["documents"].values():
                    path = root / source
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_text(source)
                for name in artifact.SPEC["includes"]:
                    path = artifact.INCLUDES / name
                    for base in (root, build / "package"):
                        (base / path).parent.mkdir(parents=True, exist_ok=True)
                        (base / path).write_text(name)
                for subdir, elf_class, machine in [("", 1, 3), ("x64", 2, 62)]:
                    data = bytearray(64)
                    data[:7] = b"\x7fELF" + bytes([elf_class, 1, 1])
                    struct.pack_into("<HH", data, 16, 3, machine)
                    path = build / "package" / artifact.EXTENSIONS / subdir / (artifact.SPEC["extension"] + ".so")
                    path.parent.mkdir(parents=True)
                    path.write_bytes(data)

                def invoke(action, *options):
                    with patch.object(sys, "argv", ["artifact_contract", action, "linux", "sm1.12", *options]):
                        artifact.main()

                invoke("stage")
                stage = build / "stage"
                (stage / "LICENSE").write_text("stale")
                with self.assertRaisesRegex(ValueError, "content differs"):
                    invoke("verify")
                (stage / "extra.txt").touch()
                with self.assertRaisesRegex(ValueError, "Unexpected staging"):
                    invoke("verify")
                invoke("stage")
                with patch.object(artifact.subprocess, "check_output", return_value="123456789\n"):
                    versioned = root / "dist/sm-ext-websocket-linux-sm1.12-1234567.zip"
                    invoke("release")
                    self.assertFalse((root / "dist/channel").exists())
                    for channel in ("develop", "latest"):
                        invoke("release", "--channel", channel)
                        alias = root / f"dist/channel/sm-ext-websocket-sm1.12-{channel}-linux.zip"
                        self.assertEqual(alias.read_bytes(), versioned.read_bytes())
                with ZipFile(root / "dist/sm-ext-websocket-linux-sm1.12-1234567.zip") as archive:
                    self.assertEqual(archive.read("LICENSE"), b"LICENSE")
                    self.assertIn("addons/sourcemod/extensions/x64/websocket.ext.so", archive.namelist())
                    self.assertNotIn("extra.txt", archive.namelist())
                (root / artifact.INCLUDES / "websocket.inc").write_text("modified")
                with self.assertRaisesRegex(ValueError, "Rebuild the public include"):
                    invoke("stage")
