# Diesl Audio

Audio plugins for songs, made by Nikolas Diesl: guitar, bass and vocal rigs, a drum machine, a synth and a set of
mixing tools. VST3 and standalone, built natively for Linux (Windows and macOS later), no Wine or yabridge.

**Plugins, screenshots, downloads and install guide: [diesl.cz/en/music](https://diesl.cz/en/music/)**

## Plugins

- **Rigs:** [AmpStack](https://diesl.cz/en/music/plugins/ampstack/), [VoxStack](https://diesl.cz/en/music/plugins/voxstack/), [BassStack](https://diesl.cz/en/music/plugins/bassstack/)
- **Instruments:** [Synth](https://diesl.cz/en/music/plugins/synth/), [Drums](https://diesl.cz/en/music/plugins/drums/)
- **Mix:** [EQ](https://diesl.cz/en/music/plugins/eq/), [Comp](https://diesl.cz/en/music/plugins/comp/), [Limiter](https://diesl.cz/en/music/plugins/limiter/), [Gate](https://diesl.cz/en/music/plugins/gate/), [Mix](https://diesl.cz/en/music/plugins/mix/), [Space](https://diesl.cz/en/music/plugins/space/), [Drum Bus](https://diesl.cz/en/music/plugins/drum-bus/)
- **Voice:** [De-esser](https://diesl.cz/en/music/plugins/de-esser/), [Tune](https://diesl.cz/en/music/plugins/tune/), [Pitch](https://diesl.cz/en/music/plugins/pitch/), [Vocoder](https://diesl.cz/en/music/plugins/vocoder/)
- **Space:** [Reverb](https://diesl.cz/en/music/plugins/reverb/), [Delay](https://diesl.cz/en/music/plugins/delay/), [Doubler](https://diesl.cz/en/music/plugins/doubler/)
- **Colour:** [Chorus](https://diesl.cz/en/music/plugins/chorus/), [Saturation](https://diesl.cz/en/music/plugins/saturation/), [Tape](https://diesl.cz/en/music/plugins/tape/), [Bitcrush](https://diesl.cz/en/music/plugins/bitcrush/)
- **Tools:** [Key](https://diesl.cz/en/music/plugins/key/), [Tuner](https://diesl.cz/en/music/plugins/tuner/)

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

More: [docs/plugins.md](docs/plugins.md) (every plugin in detail, host routing), [docs/developing.md](docs/developing.md)
(code layout, tests) and [docs/release.md](docs/release.md) (release builds, packaging).
