#!/usr/bin/env python3
"""Packs every built plugin into its own zip for the download page on diesl.cz (one zip per plugin and OS).

    scripts/package-plugins.py <build dir> <out dir> <os: linux|windows|macos> [version]

Runs where the build is: the CI runners, a Linux container (scripts/build-linux-release.sh) or a Windows PC
(docs/release.md). On Windows it also builds the installer (Inno Setup 6 or 7) when ISCC is found.

Each zip holds the plugin under one top folder, so the page can merge the ticked ones into a single zip:
    Diesl Audio/VST3/<Plugin>.vst3
    Diesl Audio/Standalone/<Plugin>        (where the plugin has one; .exe on Windows, .app on macOS)
    Diesl Audio/AU/<Plugin>.component      (macOS)
    Diesl Audio/README.txt                 (the same in every zip, so the merged zip keeps one)
    Diesl Audio/install.sh                 (Linux and macOS: installs / updates / removes for the user, packaging/<os>)
Binaries are stripped on Linux (the debug symbols are most of the size). Next to the zips it writes manifest.json:
{"version", "built", "os", "files": {"<slug>": {"file", "bytes", "name"}}, "installer": {"file", "bytes"} (Windows)};
the slug is the plugin's page on
diesl.cz ("Diesl Drum Bus" -> "drum-bus", "AmpStack" -> "ampstack").
"""
import datetime
import json
import os
import shlex
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

TOP = "Diesl Audio"

REPO = Path(__file__).resolve().parent.parent

README = {
    "linux": """Diesl Audio {version} for Linux

Free audio plugins by Nikolas Diesl: https://diesl.cz/en/music/

Install or update: open a terminal in this folder and run ./install.sh
  VST3 go to ~/.vst3, the standalone apps to ~/.local/bin (with an app menu entry). No root needed.
  ./install.sh --uninstall removes them again; presets, settings and sound kits stay.
Then rescan the plugins in your DAW. Needs a 64-bit CPU with AVX2 (about 2013 and newer) and glibc 2.38 or newer
(Ubuntu 24.04, Debian 13, Fedora 39 and newer).

More: https://diesl.cz/en/music/install/
""",
    "windows": """Diesl Audio {version} for Windows

Free audio plugins by Nikolas Diesl: https://diesl.cz/en/music/

The easy way is the installer from https://diesl.cz/en/music/download/. By hand: copy VST3\\*.vst3 into
C:\\Program Files\\Common Files\\VST3 and rescan the plugins in your DAW; the standalone apps run from anywhere.

More: https://diesl.cz/en/music/install/
""",
    "macos": """Diesl Audio {version} for macOS (Apple Silicon)

Free audio plugins by Nikolas Diesl: https://diesl.cz/en/music/

Install or update: open Terminal in this folder and run  sh install.sh
  VST3 go to ~/Library/Audio/Plug-Ins/VST3, AU to ~/Library/Audio/Plug-Ins/Components, the standalone apps to
  ~/Applications. No admin password needed. sh install.sh --uninstall removes them again.
The plugins are not signed by Apple yet: macOS blocks them as downloaded, and install.sh lifts that block from the
copies it installs. Copying them by hand works too, then run: xattr -dr com.apple.quarantine <the copied bundle>
Needs a Mac with Apple Silicon (M1 or newer) and macOS 11 or newer.

More: https://diesl.cz/en/music/install/
""",
}
README_TAIL = """
Sound kits (amp captures, cabinet IRs, drum kits, reverb spaces) are not in the download: each plugin downloads its
own from the menu > Sound kit, from the sources and under the licences listed there.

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


# A fixed id: a newer installer updates the installed one in place (and the uninstaller in Settings > Apps stays one).
APP_ID = "{{6E0F1A52-5D7B-4C3E-9B1D-D1E5A0D10A01}"


def win_path(p: Path) -> str:
    # Inno Setup runs on Windows; under Wine (testing on Linux) the Linux root is drive Z:.
    return str(p) if os.name == "nt" else "Z:" + str(p).replace("/", "\\")


def find_iscc() -> list[str] | None:
    if os.environ.get("ISCC"):
        return shlex.split(os.environ["ISCC"])
    found = shutil.which("ISCC") or shutil.which("iscc")
    if found:
        return [found]
    for version in ("7", "6"):
        default = Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / f"Inno Setup {version}" / "ISCC.exe"
        if default.exists():
            return [str(default)]
    return None


def installer_script(build: Path, out: Path, version: str) -> str:
    """The Inno Setup script: one component per plugin (all ticked), VST3 into Common Files\\VST3, standalone apps into
    Program Files\\Diesl Audio with Start menu entries. Settings, presets and sound kits are not touched."""
    lines = [
        "; Generated by scripts/package-plugins.py, do not edit (packaging/windows/README.md).",
        "[Setup]",
        f"AppId={APP_ID}",
        "AppName=Diesl Audio",
        f"AppVersion={version}",
        "AppPublisher=Nikolas Diesl",
        "AppPublisherURL=https://diesl.cz/en/music/",
        "AppSupportURL=https://diesl.cz/en/music/install/",
        "DefaultDirName={autopf}\\Diesl Audio",
        "DefaultGroupName=Diesl Audio",
        "DisableProgramGroupPage=yes",
        "DisableDirPage=yes",
        "PrivilegesRequired=admin",
        "ArchitecturesAllowed=x64compatible",
        "ArchitecturesInstallIn64BitMode=x64compatible",
        "Compression=lzma2/ultra64",
        "SolidCompression=yes",
        "LZMAUseSeparateProcess=yes",
        "WizardStyle=modern",
        f"OutputDir={win_path(out)}",
        "OutputBaseFilename=diesl-audio-windows-setup",
        "UninstallDisplayName=Diesl Audio",
        "",
        "[Types]",
        'Name: "full"; Description: "Everything"',
        'Name: "custom"; Description: "Pick the plugins"; Flags: iscustom',
        "",
        "[Components]",
    ]
    plugins = []
    for vst3 in sorted(build.glob("plugins/*/*_artefacts/Release/VST3/*.vst3")):
        name = vst3.stem
        comp = slug_of(name).replace("-", "_")
        apps = sorted((vst3.parent.parent / "Standalone").glob("*.exe"))
        plugins.append((name, comp, vst3, apps))
        extra = " (VST3 + standalone app)" if apps else ""
        lines.append(f'Name: "{comp}"; Description: "{name}{extra}"; Types: full custom')
    lines += ["", "[Files]"]
    for name, comp, vst3, apps in plugins:
        lines.append(f'Source: "{win_path(vst3)}\\*"; DestDir: "{{commoncf64}}\\VST3\\{vst3.name}"; '
                     f'Components: {comp}; Flags: ignoreversion recursesubdirs createallsubdirs')
        for app in apps:
            lines.append(f'Source: "{win_path(app)}"; DestDir: "{{app}}"; Components: {comp}; Flags: ignoreversion')
    lines += ["", "[Icons]"]
    for name, comp, vst3, apps in plugins:
        for app in apps:
            lines.append(f'Name: "{{group}}\\{app.stem}"; Filename: "{{app}}\\{app.name}"; Components: {comp}')
    lines.append('Name: "{group}\\How to install and update"; Filename: "https://diesl.cz/en/music/install/"')
    lines += ["", "[UninstallDelete]"]
    for name, comp, vst3, apps in plugins:
        lines.append(f'Type: filesandordirs; Name: "{{commoncf64}}\\VST3\\{vst3.name}"')
    return "\r\n".join(lines) + "\r\n"


def build_installer(build: Path, out: Path, version: str) -> Path | None:
    iss = out / "diesl-audio.iss"
    iss.write_bytes(installer_script(build, out, version).encode("utf-8-sig"))
    iscc = find_iscc()
    if iscc is None:
        print("installer: Inno Setup 6 (ISCC) not found, wrote only " + str(iss), file=sys.stderr)
        return None
    subprocess.run(iscc + ["/Q", win_path(iss)], check=True)
    exe = out / "diesl-audio-windows-setup.exe"
    iss.unlink()
    print(f"installer    {exe.stat().st_size / 1e6:6.1f} MB  {exe.name}")
    return exe


def main() -> int:
    if len(sys.argv) < 4:
        print(__doc__)
        return 2
    build, out, target = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(), sys.argv[3]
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
                info.external_attr = 0o644 << 16
                z.writestr(info, README[target].format(version=version) + README_TAIL)
                if target in ("linux", "macos"):
                    add_tree(z, REPO / f"packaging/{target}/install.sh", f"{TOP}/install.sh")
                for fmt, dst in staged:
                    add_tree(z, dst, f"{TOP}/{fmt}/{dst.name}")
            size = zip_path.stat().st_size
            manifest["files"][slug] = {"file": zip_path.name, "bytes": size, "name": name}
            print(f"{slug:12} {size / 1e6:6.1f} MB  {name}")

    if target == "windows" and manifest["files"]:
        installer = build_installer(build, out, version)
        if installer is not None:
            manifest["installer"] = {"file": installer.name, "bytes": installer.stat().st_size}

    (out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    if not manifest["files"]:
        print(f"no plugins under {build}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
