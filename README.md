# Diesl Audio

Audio plugins for songs, made by Nikolas Diesl: guitar, bass and vocal rigs, a drum machine, a synth and a set of
mixing tools. VST3 and standalone, built natively for Linux (Windows and macOS later), no Wine or yabridge.

**Plugins, screenshots, downloads and install guide: [diesl.cz/en/music](https://diesl.cz/en/music/)**

## Licence

Free software under the **GNU Affero General Public License v3** (see [LICENSE](LICENSE)). The plugins are built on
[JUCE](https://juce.com) 8, which is offered under AGPLv3 or a paid commercial licence; this project uses the AGPLv3
option. Anyone who gets a plugin may also get its source, change it and pass it on under the same licence. The source
of every release is this repository, at the release's tag.

Third-party code: Neural Amp Modeler core (MIT), the VST3 SDK (MIT). Sound kits and amp captures are not in this
repository; the plugins download them from their authors (Diesl Drums plays DRSKit by the DrumGizmo team, CC BY 4.0:
"Drums: DRSKit by DrumGizmo"). Details and all credits: [docs/developing.md](docs/developing.md#licensing) and the
[licence page](https://diesl.cz/en/music/licence/).

Most of the code was written by AI (Claude); the ideas, the sound and the decisions are mine.

## Bugs and ideas

Issues are welcome. This is a one-person project, so pull requests are not accepted.

## Building

CMake, Ninja, a C++20 compiler and the usual JUCE Linux packages:

```sh
git clone --recurse-submodules --shallow-submodules https://github.com/dieslnikolas/diesl-audio
cd diesl-audio
scripts/deploy.sh        # build, run the tests, install to ~/.vst3 and ~/.local/bin
```

More (every plugin, tests, release builds, packaging): [docs/developing.md](docs/developing.md) and
[docs/release.md](docs/release.md).
