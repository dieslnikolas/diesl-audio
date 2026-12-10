# Releasing the downloads on diesl.cz

The download page (diesl.cz/<lang>/music/download/) serves one zip per plugin and system, plus the Windows
installer. Each build is packed by `scripts/package-plugins.py`, put on the home server by
`scripts/publish-downloads.sh` and goes online with the next diesl-web deploy (`npm run deploy` on nikolas-debian;
its `scripts/downloads-sync.mjs` copies `~/Developing/Moje/diesl-downloads/<os>/` into the site).

Releases are built locally, not on GitHub: the repo is private, so Actions minutes are limited and paid beyond the
free quota. The workflow `.github/workflows/build.yml` stays in the repo but is **disabled** (2026-12-09,
`gh workflow disable build.yml`; `gh workflow enable build.yml` brings it back). macOS is parked in it as well
(repo variable `DIESL_MACOS=true`) and on the page it says "soon". Tests run locally (`scripts/deploy.sh`, AGENTS.md).

## Linux (this PC, no GitHub)

All of it in one command: `scripts/release-linux.sh` (build in the container with the tests, publish, deploy
diesl.cz). Step by step:

```sh
sudo systemctl start docker               # docker is installed but not enabled on this PC; stop it again afterwards
scripts/build-linux-release.sh            # Ubuntu 24.04 container: tests, then dist/linux
scripts/publish-downloads.sh --from dist/linux
```

The container is needed for portability: a build made straight on CachyOS needs glibc 2.44 and would not load on
Ubuntu or Debian. The zips carry `install.sh` (packaging/linux), which installs and updates for the user.

## Windows (a Windows PC, by hand)

Once: Visual Studio 2022 or its Build Tools with "Desktop development with C++", CMake, Ninja, Git, Python 3 and Inno
Setup 6 or 7 (`winget install Kitware.CMake Ninja-build.Ninja Git.Git Python.Python.3.13 JRSoftware.InnoSetup`), and
the repo cloned with `git clone --recursive`. Then, in PowerShell in the repo (no Developer prompt needed, the script
finds Visual Studio itself):

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build-windows-release.ps1            # build, tests, dist\windows
powershell -ExecutionPolicy Bypass -File scripts\build-windows-release.ps1 -Publish   # + copy to the server, deploy
```

`-Publish` needs passwordless SSH from that PC to `nikolas@nikolas-debian` (`-Server` picks another login); without
it, copy `dist\windows` to the Linux PC and run `scripts/publish-downloads.sh --from <folder>`. The build tree stays
in `build-windows-release\`, so the next run is incremental. Written on Linux and not run on Windows yet: the first
run may need a fix or two.

The site follows by itself: with a Windows manifest the download page gets a system switch and the installer button,
the install page a Windows section, and the "Linux only" sentence goes. The other pages (home, music overview, plugin
pages, CV) say "Linux" in plain text; update them by hand then.

That gives `dist\windows` with the zips, `diesl-audio-windows-setup.exe` (Inno Setup: one component per plugin, all
ticked; VST3 into Common Files\VST3, the standalone apps into Program Files\Diesl Audio; the same app id every time,
so a newer installer updates in place) and `manifest.json`. Copy the folder to Linux (or the server) and run
`scripts/publish-downloads.sh --from <folder>`.

The installer is not signed yet, so Windows SmartScreen asks once ("More info > Run anyway"); the install page says
so. Cloudflare takes files up to 25 MiB: the solid-compressed installer of all plugins should land around 22-23 MiB
(the Linux binaries compress to 22.6 MiB that way). If it grows over, split it (stacks / the rest).

## Version

Use `YYYY-MM-DD-<commit>` for now (what the scripts default to); it shows in the zips' README and on the page, and
the page uses it to bust the cache.
