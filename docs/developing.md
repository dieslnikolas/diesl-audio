# Diesl Audio: developer notes

How the code is laid out, built, tested and released. What the plugins do: [plugins.md](plugins.md).
Everything builds and runs natively on Linux, no Wine or yabridge.

| Path | What |
|---|---|
| `shared/` | Code shared by all plugins: effect modules, the chain, sound kit downloads, presets, look and feel |
| `shared/modules/<name>/` | One effect or instrument: parameters, DSP, page and tests |
| `plugins/ampstack/` | **AmpStack**, the guitar rig; its `tests/` hold the test suite of every plugin |
| `plugins/voxstack/`, `plugins/bassstack/` | **VoxStack** and **BassStack**, chains of the shared modules |
| `plugins/modules/` | The module plugins (Diesl EQ, Comp, Synth, Drums, ...): one line each |
| `plugins/ampstack/presets/` | AmpStack's genre presets as files (the tests load every one) |
| `packaging/` | What goes into the release zips (`install.sh`) |
| `scripts/` | Build, install and release helpers |
| `docs/` | These notes, the UI rules, release steps, sound kit picks, screenshots |
| `external/` | Third-party code as git submodules (JUCE, Neural Amp Modeler core, Signalsmith) |

Library folder `Music/AmpStack` (every Diesl plugin uses it, on every OS): `Amps/`, `Pedals/`, `Cabs/`, `Drums/`,
`Spaces/` and `Presets/`. Settings live in `~/.config/DieslAudio` (Linux), `~/Library/Application Support/Diesl Audio`
(macOS) or `%APPDATA%\Diesl Audio` (Windows).

## Modules and the Diesl plugins

Every effect block (gate, compressor, pitch, EQ, doubler, delay, reverb) is a **module** (`shared/modules/<name>/`):
parameters, DSP and page in one place.
The same module is a block in AmpStack's chain and, wrapped by `ModuleProcessor`, a plugin of its own:
**Diesl Gate**, **Diesl Comp**, **Diesl EQ**, **Diesl Pitch**, **Diesl Doubler**, **Diesl Delay** and **Diesl Reverb**
(VST3; stereo, mono works too), each with the block's presets (Guitar and Vox). Diesl Delay syncs to
the host tempo, Diesl Pitch reports its latency and has its own Low latency switch, Diesl Reverb plays the same real
spaces from `Music/AmpStack/Spaces` (its "Get spaces" button links the four OpenAIR downloads).
Parameter ids are the same in both, so an AmpStack preset's EQ settings mean the same in Diesl EQ.

```
shared/core/            EffectModule interface, DSP helpers, spectrum, signal taps
shared/ui/              look and feel, knobs and switches, ModulePage (graphs + knob row)
shared/modules/<name>/  <Name>Dsp.h, <Name>Module.h/.cpp (parameters, processing, page), <Name>Tests.cpp
shared/plugin/          ModuleProcessor: one module as a plugin, with a small header (name, on/off, meters)
shared/presets/         BlockPresets (files per block) and the preset strip in each block page header
```

A new module plugin is one line in `plugins/modules/CMakeLists.txt`:
`diesl_add_module_plugin(DieslEQ NAME "Diesl EQ" MODULE diesl::EqModule HEADER modules/eq/EqModule.h CODE Deqz ...)`.

![Diesl EQ](screenshots/Diesl-EQ.png)

## CPU

Measured on a Ryzen 7 9800X3D, 48 kHz, 128-sample buffer, with an A2 capture (EVH 5150III):

| Chain | One core |
|---|---|
| Gate + amp + EQ | ~2.3 % |
| Every block on (incl. pitch, doubler, IR) | ~5.2 % |

Blocks that are switched off cost nothing.

## How the pitch shifter works

A time-domain splice shifter (`shared/modules/pitch/`), picked over phase vocoders by A/B renders of a real guitar
DI and measurements (issue #17):

1. The input goes into a delay line that is read at the pitch ratio, so the read head drifts against the write head.
   That is plain resampling: an octave down sounds like the same string an octave lower (a bass), every harmonic exact.
2. Before the head leaves its range it jumps by a whole number of periods of the note, at least 13 ms, chosen by
   normalised cross-correlation with sub-sample refinement, and the jump is crossfaded over half its length.
3. A new pick attack (or silence) moves the head so the attack comes out 10.6 ms after it went in at every interval;
   that is the latency reported to the host, and the dry part of Dry / Wet is delayed by the same.

Measured on the DI at -12 / -5 / -2 / +12 (pitch wobble between 20 ms frames): 2.1 / 0.8 / 0.9 / 0.8 cents, tuning
under 3 cents, CPU about 0.2 % of a core. Signalsmith Stretch (MIT, a phase vocoder) is as clean only with 120 ms
blocks (120 ms latency); at 60 ms it drifts up to 7 cents and smears chords. Held notes float 4-30 ms behind; chords
at large intervals get a slight chorus, like the hardware.

## Build

Needs CMake, Ninja and a C++20 compiler, plus the usual JUCE Linux packages (ALSA, JACK/PipeWire, X11, freetype).

```sh
git clone --recurse-submodules --shallow-submodules https://github.com/dieslnikolas/diesl-audio
cd diesl-audio
scripts/deploy.sh                    # every plugin: build, run the tests, install to ~/.vst3 and ~/.local/bin
scripts/deploy.sh voxstack diesleq   # only these plugins (the tests always run)
scripts/deploy.sh --release          # with link-time optimisation (slow)
scripts/deploy.sh --check            # show what is installed
```

A host finds new plugins after a rescan (Reaper: Preferences > Plug-ins > VST > Re-scan).

## Tests

`build/plugins/ampstack/AmpStackTests_artefacts/Release/AmpStackTests [filter]` runs the one suite of every plugin:
DSP blocks (levels, tuning, latency, CPU), NAM loading at several sample rates, the processors with odd block sizes,
state and preset round trips, the library, the editors, and checks that the built VST3s load and play. Module tests
live next to their module (`shared/modules/*/…Tests.cpp`).

Optional, by environment variable: `AMPSTACK_SCREENSHOT=<dir>` writes a PNG of every page (UI changes are checked
this way, see [UI.md](UI.md)); `AMPSTACK_BENCH_MODEL=<file.nam>` benchmarks the full chain with a real capture;
`AMPSTACK_PITCH_RENDER=<dir>` with `AMPSTACK_PITCH_DI=<guitar DI .wav>` renders the pitch shifter A/B files.

Every plugin passes [pluginval](https://github.com/Tracktion/pluginval) at strictness level 8 (part of each release
build).

## Releases and CI

Releases are built locally: [release.md](release.md) (a Linux container build, a Windows script). The GitHub workflow
(`.github/workflows/build.yml`: Linux, Windows, macOS universal, tests and pluginval) is disabled while the repository
is private, because Actions minutes are paid there; it can run again once the repository is public.

A local macOS universal build: `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
"-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"`.

## Licensing

Diesl Audio is free software under the **GNU Affero General Public License v3** (see [LICENSE](LICENSE)). The
plugins are built on JUCE 8, which is offered under AGPLv3 or a paid commercial licence; this project uses the AGPLv3
option. Everyone who gets a plugin may also get its source, change it and pass it on under the same licence. The source
of every release is this repository, at the release's tag. Neural Amp Modeler core is MIT. Signalsmith Stretch and
Linear (MIT) are used only by the pitch A/B render tool in the tests, not by the plugins.

This is a one-person project: bug reports and ideas are welcome as issues, pull requests are not accepted.

Diesl Drums' kit, DRSKit 2.1 by the DrumGizmo team (drumgizmo.org), is under Creative Commons Attribution 4.0: free
to use, also in commercial music, and to pass on, as long as it is credited ("Drums: DRSKit by DrumGizmo") wherever
other credits are listed. The plugin downloads it from drumgizmo.org; it is not shipped in this repository.

The 80s kits play "80s Pop Drums" by Cyclick Samples, the House TR-8 and Techno Airbase kits SampleRadar's "493
free hardware drum machine samples", both given away by MusicRadar's SampleRadar: free to use in your
music in any way, but the samples may not be re-distributed. The plugin downloads them from MusicRadar; they are
not shipped in this repository.

