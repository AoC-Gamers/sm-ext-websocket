"""Regression checks for the two architecture slots and the final ZIP."""
import importlib.util
from pathlib import Path
import struct
import tempfile
import unittest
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
