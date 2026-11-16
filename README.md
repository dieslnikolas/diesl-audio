# Diesl Audio

Home of my own audio tools for Linux: plugins, Reaper scripts, guides and screenshots.
Everything here builds and runs natively on Linux, no Wine or yabridge.

| Path | What |
|---|---|
| `plugins/ampstack/` | **AmpStack** - guitar rig plugin (NAM amp, IR cab, gate, comp, EQ, pitch, doubler, bass voice) |
| `plugins/modules/` | **Diesl Gate**, **Diesl Comp**, **Diesl EQ** - AmpStack's blocks as plugins of their own |
| `shared/` | Code shared by all plugins: effect modules, DSP helpers, look and feel, widgets |
| `reaper/scripts/` | Reaper scripts (none yet) |
| `plugins/ampstack/presets/` | Genre presets (copies of what the generator installs) |
| `docs/` | Guides and screenshots |
| `scripts/` | Build and install helpers |
| `external/` | Third-party code as git submodules (JUCE, Neural Amp Modeler core) |

## AmpStack

![AmpStack](docs/screenshots/ampstack-AMP.png)

A full guitar chain in one native plugin (VST3, LV2, standalone):

**Gate -> Compressor -> Pitch -> Pedal -> Amp -> Cabinet IR -> EQ -> Doubler -> Delay -> Reverb**, plus a
**bass voice** (Pitch > Bass) mixed under the guitar.

- **Amp**: any [Neural Amp Modeler](https://github.com/sdatkinson/NeuralAmpModelerCore) capture, A1 and A2. Captures
  trained at another sample rate are resampled. Optional loudness normalisation, so switching captures does not jump in volume.
- **Pedal**: a second NAM slot for captured drive, fuzz or boost pedals in front of the amp.
- **Delay**: stereo, free time or tempo sync (1/4, dotted 1/8, 1/8, triplet, 1/16), ping-pong, darker repeats.
- **Reverb**: feedback delay network, room to hall, pre-delay and tone. Or **Real space**: convolution with a measured
  room, chamber, hall or cathedral from the [OpenAIR](https://www.york.ac.uk/physics-engineering-technology/research/communication-technologies/projects/open-acoustic-impulse-response-library/) library (CC BY 4.0, four curated
  spaces in the Sound kit, or any stereo IR in `Music/AmpStack/Spaces`); Size stretches the space, Decay shortens it.
- **Library browser**: watched folders for captures and IRs, search across names and folders, favourites,
  recently used. A click or an arrow key loads the file at once, so you can audition while playing.
  Prev/next arrows on the amp and cab blocks step through the library without opening anything.
- **Pitch**: an own polyphonic shifter (see below). *Octaver* adds octaves down/up, *Shift* moves everything by
  -12..+12 semitones (drop tunings). Works on chords, stays in tune, only a few ms of delay.
- **Doubler**: turns a mono take into a wide double-tracked pair (two drifting voices, slightly different tone).
- **Pitch > Bass** (was the Bass Sim block): an octave-down bass line from whatever you play, with tone, drive and its own level.
- **Library folder** `Music/AmpStack` (same on Linux, macOS and Windows): `Amps/`, `Pedals/`, `Cabs/` are created on first run
  and always watched; drop files in (subfolders are fine). `Presets/Factory` and `Presets/User` hold the presets.
  Settings live in `~/.config/DieslAudio` (Linux), `~/Library/Application Support/Diesl Audio` (macOS) or
  `%APPDATA%\Diesl Audio` (Windows).
- **Presets**: plain XML files; factory presets are never overwritten, saving one makes a user copy.
  The preset name shows `*` when the current settings differ from the saved preset.
- **Block presets**: Gate, Comp, EQ, Doubler, Delay and Reverb have their own presets in the page header
  ("Scoop", "Country squash", "Slapback", "Plate", ...). Loading one changes only that block. They are files in
  `Presets/<Block>/Factory` and `Presets/<Block>/User`, shared with the Diesl Gate / Comp / EQ plugins.
- **Tuner**: TUNER button or the T key; mutes the output while open (switchable), accurate to under half a cent.
- **Genre presets** with captures from `~/Music/Amp Models`, including L/R pairs for real double tracking
  (record twice, pan one take left and one right). Regenerate with `scripts/make-genre-presets.py`.
- Resizable UI (drag the corner), Tab cycles through the chain blocks, double-click a knob to reset it.

### Modules and the Diesl plugins

Gate, compressor and EQ are **modules** (`shared/modules/<name>/`): parameters, DSP and page in one place.
The same module is a block in AmpStack's chain and, wrapped by `ModuleProcessor`, a plugin of its own:
**Diesl Gate**, **Diesl Comp** and **Diesl EQ** (VST3, LV2, standalone; stereo-linked, mono works too).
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

![Diesl EQ](docs/screenshots/Diesl-EQ.png)

### CPU

Measured on a Ryzen 7 9800X3D, 48 kHz, 128-sample buffer, with an A2 capture (EVH 5150III):

| Chain | One core |
|---|---|
| Gate + amp + EQ | ~2.3 % |
| Every block on (incl. pitch, doubler, bass sim, IR) | ~5.2 % |

Blocks that are switched off cost nothing.

### How the pitch shifter works

Off-the-shelf phase-vocoder shifters need 100 ms+ blocks to stay in tune; at 20 ms they were 20-140 cents off.
AmpStack uses its own design instead (`src/dsp/BandShifter.*`):

1. A bank of complex band-pass filters (6 per octave, 50 Hz-6 kHz) splits the input into analytic bands.
2. Every sample, each band reports its amplitude and instantaneous frequency.
3. A band louder than both neighbours marks a partial. It is resynthesised as a sine at *k* times its frequency,
   with the amplitude corrected for where the partial sits on the band's slope.
4. A band whose louder neighbour runs at the same frequency inherits that neighbour's phasor, so a note that
   bends from one band into the next continues without a phase jump.

Result (from the test suite): tuning error under 0.5 cent across the guitar range for any interval, level within
1 dB, chords keep every note, about 8 ms until a new note is at half level. Related work: Thuillier & Välimäki,
"Real-time polyphonic octave doubling for the guitar" (2016), and phase-locked vocoders.

## Build

Needs CMake, Ninja and a C++20 compiler, plus the usual JUCE Linux packages (ALSA, JACK/PipeWire, X11, freetype).

```sh
git clone --recurse-submodules --shallow-submodules <repo>
cd diesl-audio
scripts/deploy.sh          # build, run the tests, install to ~/.vst3, ~/.lv2 and ~/.local/bin (ampstack, diesl-eq, ...)
scripts/deploy.sh --check  # show what is installed
```

Reaper finds the plugin after a restart (or Preferences > Plug-ins > VST > Re-scan).

## Tests

`build/plugins/ampstack/AmpStackTests_artefacts/Release/AmpStackTests [filter]` runs the suite: DSP blocks
(levels, tuning, latency, CPU), NAM loading at several sample rates, the full processor with odd block sizes,
state and preset round trips, the library and the editor. `AMPSTACK_SCREENSHOT=<dir>` also writes a PNG of every
block's page; `AMPSTACK_BENCH_MODEL=<file.nam>` benchmarks the full chain with a real capture.

Module tests live next to their module (`shared/modules/*/…Tests.cpp`) and run in the same suite, together
with checks that the Diesl plugins' parameters are exactly AmpStack's and that the built VST3s load and play.

All four plugins pass [pluginval](https://github.com/Tracktion/pluginval) at strictness level 8.

## Builds

`.github/workflows/build.yml` builds every plugin on Linux, Windows (MSVC) and macOS (universal arm64 + x86_64):
VST3, LV2 and standalone everywhere, AU on macOS. Each run also runs the test suite and pluginval (VST3,
strictness 8). It does not run on every push (private repo, macOS minutes count ten times):

- **By hand**: Actions > Build > Run workflow, or `gh workflow run build.yml --ref <branch>`.
- **On a tag**: `git tag v0.3.0 && git push origin v0.3.0` also creates a draft GitHub release with the zips.

Each run uploads one zip per OS (`DieslAudio-<ref>-Linux.zip`, `-Windows.zip`, `-macOS.zip`) with `VST3/`,
`LV2/`, `AU/` (macOS) and `Standalone/` inside: the run's page under Artifacts, or `gh run download <run-id>`.
The macOS builds are not signed or notarised yet, so macOS asks before opening them
(`xattr -dr com.apple.quarantine <bundle>` clears that).

A local macOS universal build: `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
"-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"`.

## Licensing

Not decided yet. JUCE 8 is available under AGPLv3 (or a commercial licence), so a public release of these
plugins would be AGPLv3. Neural Amp Modeler core is MIT.
