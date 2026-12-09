#!/usr/bin/env python3
"""Packs every built plugin into its own zip for the download page on diesl.cz (one zip per plugin and OS).

    scripts/package-plugins.py <build dir> <out dir> <os: linux|windows|macos> [version]

Each zip holds the plugin under one top folder, so the page can merge the ticked ones into a single zip:
    Diesl Audio/VST3/<Plugin>.vst3
    Diesl Audio/Standalone/<Plugin>        (where the plugin has one; .exe on Windows, .app on macOS)
    Diesl Audio/AU/<Plugin>.component      (macOS)
    Diesl Audio/README.txt                 (the same in every zip, so the merged zip keeps one)
Binaries are stripped on Linux (the debug symbols are most of the size). Next to the zips it writes manifest.json:
{"version", "built", "os", "files": {"<slug>": {"file", "bytes", "name"}}}; the slug is the plugin's page on
diesl.cz ("Diesl Drum Bus" -> "drum-bus", "AmpStack" -> "ampstack").
"""
import datetime
import json
import os
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

TOP = "Diesl Audio"

README = """Diesl Audio {version} ({os})

Free audio plugins by Nikolas Diesl: https://diesl.cz/en/music/

Install (copy the folders inside "{top}"):
  Linux:   VST3/*.vst3 into ~/.vst3; the standalone apps run from anywhere. Needs a CPU with AVX2 (2013+).
  Windows: VST3\\*.vst3 into C:\\Program Files\\Common Files\\VST3.
  macOS:   VST3/*.vst3 into ~/Library/Audio/Plug-Ins/VST3, AU/*.component into ~/Library/Audio/Plug-Ins/Components.
Then rescan the plugins in your DAW.

Sound kits (amp captures, cabinet IRs, drum kits, reverb spaces) are not in the zip: each plugin downloads its own
from the menu > Sound kit, from the sources and under the licences listed there.

Licence and credits: https://diesl.cz/en/music/licence/
"""


def slug_of(name: str) -> str:
    base = name[len("Diesl "):] if name.startswith("Diesl ") else name
    return base.lower().replace(" ", "-")


def strip(path: Path) -> None:
    for f in ([path] if path.is_file() else [p for p in path.rglob("*") if p.is_file()]):
        with open(f, "rb") as fh:
            if fh.read(4) == b"\x7fELF":
                subprocess.run(["strip", "--strip-unneeded", str(f)], check=False, stderr=subprocess.DEVNULL)


def add_tree(z: zipfile.ZipFile, src: Path, arc: str) -> None:
    if src.is_file():
        info = zipfile.ZipInfo(arc, date_time=(2026, 1, 1, 0, 0, 0))
        info.external_attr = (0o755 if os.access(src, os.X_OK) else 0o644) << 16
        info.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(info, src.read_bytes(), compresslevel=9)
        return
    for child in sorted(src.iterdir()):
        add_tree(z, child, f"{arc}/{child.name}")


def main() -> int:
    if len(sys.argv) < 4:
        print(__doc__)
        return 2
    build, out, target = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3]
    version = sys.argv[4] if len(sys.argv) > 4 else "dev"
    out.mkdir(parents=True, exist_ok=True)
    manifest = {"version": version, "built": datetime.date.today().isoformat(), "os": target, "files": {}}

    for vst3 in sorted(build.glob("plugins/*/*_artefacts/Release/VST3/*.vst3")):
        name = vst3.stem
        release = vst3.parent.parent
        with tempfile.TemporaryDirectory() as tmp:
            stage = Path(tmp)
            parts = [("VST3", vst3)]
            for fmt, pattern in (("Standalone", "Standalone/*"), ("AU", "AU/*.component")):
                parts += [(fmt, p) for p in sorted(release.glob(pattern))]
            staged = []
            for fmt, src in parts:
                dst = stage / fmt / src.name
                dst.parent.mkdir(parents=True, exist_ok=True)
                (shutil.copytree if src.is_dir() else shutil.copy2)(src, dst)
                if target == "linux":
                    strip(dst)
                staged.append((fmt, dst))
            slug = slug_of(name)
            zip_path = out / f"{slug}.zip"
            with zipfile.ZipFile(zip_path, "w") as z:
                info = zipfile.ZipInfo(f"{TOP}/README.txt", date_time=(2026, 1, 1, 0, 0, 0))
                z.writestr(info, README.format(version=version, os=target, top=TOP))
                for fmt, dst in staged:
                    add_tree(z, dst, f"{TOP}/{fmt}/{dst.name}")
            size = zip_path.stat().st_size
            manifest["files"][slug] = {"file": zip_path.name, "bytes": size, "name": name}
            print(f"{slug:12} {size / 1e6:6.1f} MB  {name}")

    (out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    if not manifest["files"]:
        print(f"no plugins under {build}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
