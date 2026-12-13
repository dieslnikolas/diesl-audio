# Building the release packages

Release builds are made locally, one script per system. Each one builds every plugin in Release, runs the test suite
and packs the result with `scripts/package-plugins.py` into `dist/<os>/`:

- one zip per plugin (`<slug>.zip`), each under a top folder `Diesl Audio/` so several can be merged into one;
- on Linux an `install.sh` in every zip (packaging/linux: installs, updates and removes for the user, no root);
- on Windows `diesl-audio-windows-setup.exe` (Inno Setup: one component per plugin, all ticked; VST3 into
  `Common Files\VST3`, the standalone apps into `Program Files\Diesl Audio` with Start menu entries; the same app id
  every time, so a newer installer updates in place);
- `manifest.json` with the version and every file's size, for whatever publishes them.

Publishing the packages (the download page on diesl.cz) is not part of this repository.

Every published build gets a git tag named like its version (`YYYY-MM-DD-<commit>`) on the commit it was built from:
the AGPLv3 promises the source of each release, and the tag is where it is. The publishing side (diesl-web's
`release-linux.sh`) tags and pushes it; a build published another way is tagged by hand:
`git tag -a <version> <commit> -m "Release <version>" && git push origin <version>`.

The GitHub workflow (`.github/workflows/build.yml`) is disabled for now (it was off while the repo was private and
Actions minutes were paid; see #11 and #41 for turning it on).
Its macOS job is parked as well (repo variable `DIESL_MACOS=true`); the macOS release has its own workflow below.

## Linux

```sh
scripts/build-linux-release.sh [version]      # default version: YYYY-MM-DD-<commit>; JOBS=n for the compile jobs
```

It builds in an Ubuntu 24.04 container (docker or podman): a build made straight on a rolling distribution needs its
newer glibc and would not load elsewhere. The container's glibc 2.38 runs on Ubuntu 24.04, Debian 13, Fedora 39 and
newer. The build tree stays in `build-linux-release/`, so the next run is incremental (about 20 minutes from scratch
with 4 jobs). The binaries need a CPU with AVX2 (`DIESL_ARCH_FLAGS`).

## Windows

Without a Windows PC: Actions > **Windows release** > Run workflow (`gh workflow run windows-release.yml`) runs the
same script on a GitHub runner (free for the public repo) and uploads `dist\windows` as the artifact `windows-release`
(`gh run download <run-id> -n windows-release -D dist/windows`). Then publish it like the Linux build and tag the commit.

On a Windows PC:

Once: Visual Studio 2022 or its Build Tools with "Desktop development with C++", CMake, Ninja, Git, Python 3 and Inno
Setup 6 or 7:

```powershell
winget install Kitware.CMake Ninja-build.Ninja Git.Git Python.Python.3.13 JRSoftware.InnoSetup
git clone --recursive <repo url>
Set-ExecutionPolicy -Scope CurrentUser RemoteSigned      # PowerShell's default blocks every script
```

Then in PowerShell in the repo (the script finds Visual Studio itself, no Developer prompt needed):

```powershell
.\scripts\build-windows-release.ps1 [-Version <text>] [-Jobs <n>]
```

The build tree stays in `build-windows-release\`.

The installer is not signed, so Windows SmartScreen asks once ("More info > Run anyway"). The download page takes
files up to 25 MiB: the solid-compressed installer of all plugins should land around 22-23 MiB (the Linux binaries
compress to 22.6 MiB that way); the script warns when it grows over.

## macOS

Without a Mac: Actions > **macOS release** > Run workflow (`gh workflow run macos-release.yml`) runs
`scripts/build-macos-release.sh` on a GitHub runner (free for the public repo, about 40 minutes) and uploads `dist/macos`
as the artifact `macos-release` (`gh run download <run-id> -n macos-release -D dist/macos`). Then publish it like the
others and tag the commit. On a Mac with the Xcode command line tools, CMake, Ninja and Python 3 the script runs as is.

- **Apple Silicon only** (arm64, macOS 11+): a universal build doubles the size and Intel Macs are on their way out.
- **VST3, AU and the stacks' standalone apps**, `-dead_strip` and `strip -x` (10.5 -> 4.5 MB per plugin), then an
  ad-hoc signature (`codesign --sign -`) on every bundle: Apple Silicon runs no unsigned code at all.
- **Not signed by Apple** (no Developer ID, no notarisation): macOS blocks everything a browser downloaded. The zips
  carry `packaging/macos/install.sh`, run as `sh install.sh` in Terminal (a script run that way is not checked); it
  copies the bundles to `~/Library/Audio/Plug-Ins/{VST3,Components}` and `~/Applications` and lifts the quarantine
  from the copies.
- **Not tried on a real Mac yet** (2026-12-13): only the test suite on the runner. No pluginval in this workflow.

## Version

`YYYY-MM-DD-<commit>` unless given; it shows in the zips' README and in `manifest.json`.

## Tests with windows

Some tests (pluginval's editor tests, standalone apps) open windows. On a KDE desktop run them through
`scripts/headless.sh <command>`, an invisible display that ends with the command; elsewhere pass pluginval
`--skip-gui-tests`.
