"""Stage the declared files, check both native ABIs, then read back the ZIP."""
import argparse
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile

ROOT = Path(__file__).resolve().parents[2]
SPEC = json.loads(Path(__file__).with_name("package-map.json").read_text())
INCLUDES = Path("addons/sourcemod/scripting/include")
EXTENSIONS = Path("addons/sourcemod/extensions")


def is_elf_library(data, bits):
    elf_class, machine = (1, 3) if bits == 32 else (2, 62)
    return (len(data) >= 64 and data[:7] == b"\x7fELF" + bytes([elf_class, 1, 1])
            and struct.unpack_from("<HH", data, 16) == (3, machine))


def is_pe_library(data, bits):
    if len(data) < 64 or data[:2] != b"MZ":
        return False
    offset = struct.unpack_from("<I", data, 60)[0]
    if offset + 26 > len(data) or data[offset:offset + 4] != b"PE\0\0":
        return False
    machine = struct.unpack_from("<H", data, offset + 4)[0]
    flags, magic = struct.unpack_from("<HH", data, offset + 22)
    expected = (0x14c, 0x10b) if bits == 32 else (0x8664, 0x20b)
    return bool(flags & 0x2000) and (machine, magic) == expected


def check_binary(data, platform, bits):
    valid = is_elf_library(data, bits) if platform == "linux" else is_pe_library(data, bits)
    if not valid:
        raise ValueError(f"Expected {platform} {bits}-bit shared library")


def payload(platform, sdk):
    build = ROOT / ".build" / platform / sdk
    if json.loads((build / "complete.json").read_text()) != {"platform": platform, "sdk": sdk}:
        raise ValueError("Invalid build receipt")
    package = build / "package"
    documents = dict(SPEC["documents"])
    if platform == "windows":
        documents.update(SPEC["windowsDocuments"])
    sources = {name: ROOT / source for name, source in documents.items()}
    for name in SPEC["includes"]:
        include = INCLUDES / name
        if (package / include).read_bytes() != (ROOT / include).read_bytes():
            raise ValueError(f"Rebuild the public include {include}")
        sources[include.as_posix()] = ROOT / include
    suffix = ".so" if platform == "linux" else ".dll"
    for bits, folder in [(32, EXTENSIONS), (64, EXTENSIONS / "x64")]:
        path = folder / (SPEC["extension"] + suffix)
        check_binary((package / path).read_bytes(), platform, bits)
        sources[path.as_posix()] = package / path
    for path in sources.values():
        if path.is_symlink() or not path.is_file() or not path.stat().st_size:
            raise ValueError(f"Missing or invalid package input {path}")
    return sources


def verify_stage(stage, sources):
    paths = list(stage.rglob("*"))
    if any(path.is_symlink() for path in paths):
        raise ValueError("Symlink in staging")
    if {p.relative_to(stage).as_posix() for p in paths if p.is_file()} != set(sources):
        raise ValueError("Unexpected staging contents")
    for name, source in sources.items():
        if (stage / name).read_bytes() != source.read_bytes():
            raise ValueError(f"Staged content differs for {name}")


def verify_zip(path, sources):
    with ZipFile(path) as archive:
        if sorted(archive.namelist()) != sorted(sources):
            raise ValueError("Unexpected ZIP members")
        for name, source in sources.items():
            if archive.read(name) != source.read_bytes():
                raise ValueError(f"ZIP content differs for {name}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("stage", "verify", "release"))
    parser.add_argument("platform", choices=("linux", "windows"))
    parser.add_argument("sdk", choices=("sm1.12", "sm1.13"))
    parser.add_argument("--channel", choices=("develop", "latest"))
    args = parser.parse_args()
    sources = payload(args.platform, args.sdk)
    stage = ROOT / ".build" / args.platform / args.sdk / "stage"
    if args.action == "stage":
        if stage.exists():
            shutil.rmtree(stage)
        for name, source in sources.items():
            dest = stage / name
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, dest)
    verify_stage(stage, sources)
    if args.action == "release":
        revision = subprocess.check_output(["git", "-C", ROOT, "rev-parse", "HEAD"], text=True).strip()[:7]
        os_label = "win" if args.platform == "windows" else args.platform
        name = f"sm-ext-websocket-{os_label}-{args.sdk}-{revision}.zip"
        dest = ROOT / "dist" / name
        dest.parent.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=dest.parent) as temp:
            candidate = Path(temp) / name
            with ZipFile(candidate, "w", ZIP_DEFLATED) as archive:
                for member in sorted(sources):
                    archive.write(stage / member, member)
            verify_zip(candidate, sources)
            os.replace(candidate, dest)
            if args.channel:
                channel_dir = dest.parent / "channel"
                channel_dir.mkdir(exist_ok=True)
                channel_zip = channel_dir / f"sm-ext-websocket-{args.sdk}-{args.channel}-{args.platform}.zip"
                shutil.copyfile(dest, candidate)
                os.replace(candidate, channel_zip)
                print(channel_zip)
        print(dest)


if __name__ == "__main__":
    main()
