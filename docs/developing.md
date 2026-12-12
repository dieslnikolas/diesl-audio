# Diesl Audio: developer notes

The long version of the README: what each plugin does, how it is built, tested and packed. The short README is at the
root.

Home of my own audio tools for Linux: plugins, Reaper scripts, guides and screenshots.
Everything here builds and runs natively on Linux, no Wine or yabridge.

| Path | What |
|---|---|
| `plugins/ampstack/` | **AmpStack** - guitar rig plugin (NAM amp, IR cab, gate, comp, EQ, pitch, doubler) |
| `plugins/voxstack/` | **VoxStack** - the vocal chain, built from the same modules |
| `plugins/bassstack/` | **BassStack** - the bass rig (DI blend, NAM bass amp, cab, comp, drive, octave) |
| `plugins/modules/` | **Diesl Gate**, **Comp**, **EQ**, **De-esser**, **Pitch**, **Doubler**, **Delay**, **Reverb** - the blocks as plugins of their own |
| `shared/` | Code shared by all plugins: effect modules, DSP helpers, look and feel, widgets |
| `reaper/scripts/` | Reaper scripts (none yet) |
| `plugins/ampstack/presets/` | Genre presets (copies of what the generator installs) |
| `docs/` | Guides and screenshots |
| `scripts/` | Build and install helpers |
| `external/` | Third-party code as git submodules (JUCE, Neural Amp Modeler core) |

## AmpStack

![AmpStack](docs/screenshots/ampstack-AMP.png)

A full guitar chain in one native plugin (VST3, standalone):

**Gate -> Compressor -> Pitch -> Pedal -> Amp -> Cabinet IR -> EQ -> Doubler -> Delay -> Reverb**.

- **Amp**: any [Neural Amp Modeler](https://github.com/sdatkinson/NeuralAmpModelerCore) capture, A1 and A2. Captures
  trained at another sample rate are resampled. Optional loudness normalisation, so switching captures does not jump in volume.
- **Compressor**: six characters (Clean, Opto, FET, Bus glue, Leveler + peaks, Limiter), parallel Mix, and in the
  Diesl Comp plugin Ducking from a sidechain input (channels 3/4 in Reaper). Presets for guitar, vocals, bass, buses
  and drums ("Vocal leveler + peaks", "Drums parallel smash", "Duck under the vocal", ...).
- **Full-rig captures**: a capture with the cabinet inside (NAM metadata `gear_type` with `cab`, or a name like
  "full rig", "+ cab", "4x12") switches CAB off when you pick it, so the cabinet is never applied twice; an amp-head
  capture after it switches CAB back on. The library marks them FULL RIG and can show only those.
- **Pedal**: a second NAM slot for captured drive, fuzz or boost pedals in front of the amp.
- **Delay**: stereo, free time or tempo sync (1/4, dotted 1/8, 1/8, triplet, 1/16), ping-pong, darker repeats.
- **Reverb**: feedback delay network, room to hall, pre-delay and tone. Or **Real space**: convolution with a measured
  room, chamber, hall or cathedral from the [OpenAIR](https://www.york.ac.uk/physics-engineering-technology/research/communication-technologies/projects/open-acoustic-impulse-response-library/) library (CC BY 4.0, four curated
  spaces in the Sound kit, or any stereo IR in `Music/AmpStack/Spaces`); Size stretches the space, Decay shortens it.
  Reverb block presets Real room, Real chamber, Real hall, Cathedral and Vocal real hall bring their space along
  (block presets can carry a file now), and the genre presets "Ambient - Cathedral Clean" and "Indie - Stairwell
  Jangle" use them.
- **Library browser**: watched folders for captures and IRs, search across names and folders, favourites,
  recently used. A click or an arrow key loads the file at once, so you can audition while playing.
  Prev/next arrows on the amp and cab blocks step through the library without opening anything.
- **Pitch**: one shifter (see below), **Interval** -12..+12 semitones, **Dry / Wet**, **Tone** (a low-pass on the
  shifted sound only) and **Glide**. -12 with Tone around 500 Hz is a bass line from your guitar (Pitch at 100 %
  and the amp off: the "Bass - From Guitar" preset), -2 is drop D, -5 / +7 are harmonies. Reports 10.6 ms to the host;
  in Low latency mode (menu > Settings) it jumps single periods with short crossfades: about 3 ms on pick attacks and
  roughly half the delay on held notes, for a bit more wobble.
- **Doubler**: turns a mono take into a wide double-tracked pair (two drifting voices, slightly different tone).
- **Library folder** `Music/AmpStack` (same on Linux, macOS and Windows): `Amps/Guitar/`, `Pedals/`, `Cabs/Guitar/` are
  created on first run and always watched; drop files in (subfolders are fine). Bass gear sits next to them in
  `Amps/Bass/` and `Cabs/Bass/`, the drum kits in `Drums/`, the reverb spaces in `Spaces/`. Guitar packs from before
  the Guitar folders (loose in `Amps/` and `Cabs/`) move there on AmpStack's first start; presets and saved projects
  that point at the old place still find them. `Presets/Factory` and `Presets/User` hold the presets.
  Settings live in `~/.config/DieslAudio` (Linux), `~/Library/Application Support/Diesl Audio` (macOS) or
  `%APPDATA%\Diesl Audio` (Windows).
- **Presets**: plain XML files; factory presets are never overwritten, saving one makes a user copy.
  The preset name shows `*` when the current settings differ from the saved preset.
- **Block presets**: Gate, Comp, EQ, Doubler, Delay and Reverb have their own presets in the page header
  ("Scoop", "Country squash", "Slapback", "Plate", ...). Loading one changes only that block. They are files in
  `Presets/<Block>/Factory` and `Presets/<Block>/User`, shared with the Diesl plugins.
- **Tuner**: TUNER button or the T key; mutes the output while open (switchable), accurate to under half a cent.
- **Genre presets** with captures from `~/Music/Amp Models`, including L/R pairs for real double tracking
  (record twice, pan one take left and one right). Regenerate with `scripts/make-genre-presets.py`.
- Resizable UI (drag the corner), Tab cycles through the chain blocks, double-click a knob to reset it.

## VoxStack

![VoxStack](docs/screenshots/voxstack-DE-ESS.png)

AmpStack's idea for vocals (VST3, standalone `voxstack`): **Gate -> Tune -> Compressor -> EQ -> Saturation -> De-esser ->
Pitch -> Vocoder -> Doubler -> Delay -> Reverb -> Output -> Limiter**, all the shared modules, so every page is the one
of the matching Diesl plugin. Presets first: the bar at the top loads a whole vocal chain - Pop lead, Rock lead,
Punk shout, Ballad (a real hall), Warm lead (body without the mud: a dynamic low mid cut), Rap and spoken, Backing vocals wide, Octave double, Telephone, Ambient wash (York
Minster) - levelled to the same loudness; each block keeps its own presets on its page. The chain is generic
(`shared/chain/`: `ChainProcessor`, `ChainEditor`), a new chain is a list of modules and its presets.

**Tune** (also the Diesl Tune plugin) is pitch correction like Graillon: Key, Scale, Speed (0 = the hard snap),
Amount, and a picture of the sung and the corrected pitch. **Vocoder** (also Diesl Vocoder) plays your words on a
built-in carrier that follows your pitch (Robot, Chord, Whisper) or on a synth fed to the plugin's sidechain
(channels 3/4; VoxStack has the sidechain input too). In Reaper the Nikous toolbar does the routing: select the vocal
track, **Side > Vocode with a synth** - a Serum 2 track under it, armed, heard only through the vocoder. The
Vocoder's picture says whether a synth is heard on 3/4.

**Saturation** (also Diesl Saturation): Tape, Tube or Console, twice oversampled; Drive changes the character, not
the volume. The **Limiter** is VoxStack's last block, after the Output level: a safety net (no lookahead, no latency)
that keeps the track under the Ceiling. As **Diesl Limiter** it has a **Master** mode too: 2 ms lookahead, so it can
push a whole song loud without clicks, and an **Input** that sets the loudness (put it last on the master). The compressor has a **Peaks + leveler** type too: a FET catches the peaks,
then an opto levels the rest (the 1176 into LA-2A studio pair).

VoxStack's window works like AmpStack's: the same header (presets by purpose with the unsaved-changes question,
CPU / RAM / LAT with a per-block latency breakdown, the Low latency bolt, the tuner on T, IN / OUT with the LIMIT
pill, the main menu with What's new), Tab through the blocks.

## BassStack

![BassStack](docs/screenshots/bassstack-AMP.png)

A bass rig next to AmpStack and VoxStack (VST3, standalone `bassstack`), the same chain window: **Gate -> Octave
(Pitch) -> Compressor -> Bass Drive -> Bass Amp -> EQ -> Output -> Limiter**. The **Bass Drive** drives only the
sound above its Crossover (Linkwitz-Riley split), so the low end stays clean under the grit. The **Bass Amp** plays a
NAM bass amp capture (`Music/AmpStack/Amps/Bass`) and a bass cab IR (`Cabs/Bass`), and blends the clean DI from
before the Drive back in parallel (DI Blend), with its own Low cut and High cut on the amp side so the lows can come
from the DI alone; the DI is delayed by the capture's latency, which is reported. Presets for punk rock, indie,
ambient and synthwave plus Fingers DI and Slap; the Compressor has Bass fingers / pick / slap presets, the EQ Punk
pick bite, Indie round and Synthwave sub. The captures and the cab (Ampeg SVT-CL, SansAmp Bass Driver, Ampeg 8x10)
are optional rows of AmpStack's Sound kit, free on TONE3000 and never shipped; without them the Amp plays the DI.

**Tune** has a one-octave keyboard: click keys to allow or forbid notes (the Scale becomes Custom), the note you sing
glows; **Auto key** listens to the voice and sets Key and Scale by itself. **Diesl Key** names the key of whatever plays
through it (put it on the master). Its **Song key** follows the detection (Follow) or is picked by hand; it is a
parameter, so host scripts can hand it on (the Nikous Key button sends it to ChordGun and every autotune). **Diesl Tuner** is AmpStack's tuner
as a plugin of its own (A4 430-450 Hz, Mute).

**Diesl Reverb, Delay and Doubler** have a **Return** switch: only the effect, no dry sound, for an FX return track
(or an ADT track) that other tracks send to. AmpStack and VoxStack leave it out. The Reverb picture shows the
ducked tail (and dashed, the tail without ducking) and the reverb's EQ as a curve: where it rings.
The Reverb's **Gate** makes it the 80s gated reverb: each hit opens a big tail that stops dead the set time later
(presets Gated snare, Gated toms, Gated return).

**AmpStack's acoustic sim** turns an electric guitar into an acoustic: with the amp off, the Cab plays a guitar body
(Dreadnought or Parlor, impulse responses AmpStack writes into `Cabs/Guitar/Diesl Acoustic Body`), the EQ takes the pickup's
mid honk out and adds the string sparkle. Presets Acoustic - Sim Dreadnought, Sim Parlor and Sim 12-string (an octave
up mixed in).

The **EQ** works like a FabFilter: drag the points on the curve (the cuts sideways, the shelves up and down, the
two mids anywhere; Shift = fine, double-click = reset, the wheel = gain). Right-click makes a band **Dynamic**: its
point then pulses while it acts, a dot shows the gain right now, the wheel sets its threshold. Diesl EQ opens big
(1100 x 760); in the stacks the curve takes all the room the page has.

**Diesl Chorus, Diesl Bitcrush and Diesl Tape** (#38) are effects of their own, not blocks of the stacks: a Juno-style
chorus (presets Juno I, II, I+II), fewer bits and a lower sample rate (12-bit sampler, 8-bit console, robot), and
lo-fi tape (drive, wow and flutter, hiss, age; Studio reel to Worn cassette).

**Diesl Mix** (#25) goes on the master: the group buses come in on its channels 3/4 (Drums), 5/6 (Bass), 7/8
(Guitars), 9/10 (Vox), the rest on 1/2. It shows each group's spectrum, level and share, names the worst clash, mixes
the groups with a gain and a tilt each, dips one group where it clashes (Dip the clash aims it at the worst clash),
tilts the whole mix and ends in the master limiter. In Reaper: the master track with 10 channels, and each
group bus's master send moved from 1/2 to its pair, or the group counts twice.

**Diesl Space** (#24) makes room for another track, like Trackspacer: put it on the guitar bus, send the vocal to its
sidechain (channels 3/4), and the guitars dip only at the frequencies the vocal uses right now, by as much as it asks
for (24 bands, 40 Hz to 16 kHz). **Amount** is the one knob that matters; Range, Speed and Low / High tune it. Presets
Guitars under vocal, Bass under kick (kick on 3/4, only the lows) and more. Instead of the sidechain, **Source** can
pick another Diesl plugin by its track's name (any Diesl plugin on the vocal track, say): Space then ducks against the
band levels it publishes, no send needed, and nothing dips while it is silent or gone.

**Diesl Drum Bus** is the drum bus in one plugin, for any drums: a transient shaper (Attack and Sustain +/-, it
follows the shape of a hit, not its level), Low (kick weight, less box, no rumble) and Sub, parallel Smash (the
Comp's FET) with Mix, Tape's Warmth with Drive, and a soft clipper; Punch turns more of it up at once. Presets Punk
room smash, Indie tight, Lo-fi squash, Synthwave 80s bus, Ambient soft. Diesl Drums uses the same module on its kit
bus.

**Diesl Synth** is the one instrument: a small synth for pads, leads and bass (Serum stays the big one). Two
oscillators, each with an on / off switch and **its own unison** (up to 8 copies with their own detune; band-limited saw, square with pulse width, triangle, sine, or a **wavetable**: Analog, Vowel, Sweep,
Organ, moved through with Shape) plus sub and noise, one filter (low-, high- or band-pass with drive and key
tracking), two envelopes, two LFOs (free or synced), the unison's stereo width, 8 voices or Mono / Legato
with glide, an **arpeggiator** (Up, Down, Up-down, Random or As played; 1/4 to 1/32 and triplets in the song's tempo,
1-4 octaves, gate, Hold, and a 16-step pattern clicked in a grid: each step a note, an accent or a rest), then the shared Chorus, Delay and Reverb. About 175 presets (50 or more per style), levelled to the same loudness and carrying
their effects: **Ambient** (Warm pad, Dark drone, Shimmer swell, Breathing choir, Sine bells, ...), **Synthwave**
(74: Outrun bass, Juno pad, Strings 1984, DX keys, Reed lead, Hero lead, the warm Cruising pad and Golden hour keys,
the dark Darksynth bass, Neon blood lead, Hallway stab and Acid panic, and twelve that live on their LFOs: Juno PWM
strings, Prophet brass, Rain city lead and pad, Oberheim sweep, Tremolo keys, Filter LFO bass, PWM bass, Sample and
hold, String machine, Nostalgia lead, Sweeping table pad, ...), **Lo-fi** (Dusty keys, Tremolo
piano, Wobbly pad, Cassette lead, Soft bass, Vinyl choir, ...), plus Init, Indie keys and Punk-friendly bass. The
preset menu sorts the styles as **Style > Category > preset**, with the same categories in every style: Pads, Keys,
Leads, Plucks & arps, Bass, Textures & FX.

![Diesl Synth](docs/screenshots/Diesl-Synth.png)

![Diesl Synth preset menu](docs/screenshots/Diesl-Synth-Menu.png)
**Diesl Drums** plays one real acoustic kit, instead of EZdrummer: **DRSKit 2.1** from DrumGizmo (a handmade DRS
kit with Paiste cymbals, 13 mics; CC BY 4.0, see Licensing). The kit is not in the repo: **Download** on the page
fetches the 2.6 GB zip from drumgizmo.org into the library (`Music/AmpStack/Drums`, a broken download goes on where
it stopped), unpacks the pieces the plugin plays (about 1.8 GB) and loads them (about 270 MB in memory, shared by
every Diesl Drums in the host). MIDI in on the **General MIDI drum map**, so Reaper MIDI items and GM grooves (also
EZdrummer's, exported as GM) play without remapping: kick 35/36, snare 38/40, side stick 37, hi-hat 42/44/46 (and
EZdrummer's 22/26), toms 50/48 (rack), 47/45 and 43/41 (floor toms), crash 49/55 and 57/52, ride 51/59, bell 53.
Velocity picks among the recorded hits (up to 20 per piece) with round robin, the closed hat and the pedal choke the
open one. One page: a pad per piece (level, pan, tune, decay, on/off; a click plays it, higher is harder), the
overhead and room mics as two knobs, Master, then the kit bus from the shared modules: EQ, Drum Bus (whose smash is
the Comp's FET) and Reverb. Presets Natural, Dry and tight, Punk rock, Punk room, Indie, Indie dry, Ballad, Ballad
brushes feel, levelled to the same loudness. Twelve pads in two rows: kick, snare, **clap** (D#, GM 39), rim (C#,
GM 37), hi-hat, **perc** (tambourine, cowbell, shaker: GM 54, 56, 69, 70, 82), three toms, two crashes and ride.
Besides the acoustic kit the plugin makes five electronic kits itself, nothing to download: **House** (built in),
**Synthwave** (gated snare, Simmons toms), **Ambient earthy** (soft, close, woody), **Ambient space** (every hit far
away in a huge, bright space; presets Universe and Deep space) and **Lo-fi** (dusty and crushed, like a sampled
record), each with its presets. For house and techno, two real machines from the free **Drum Hardware** pack (an
optional 252 MB row in the Sound kit): **House TR-8** (Roland TR-8; presets House, Deep house) and **Techno Airbase**
(Jomox Airbase 99; presets Techno, Warehouse). For synthwave, five **80s kits** play real drum machine
samples from the free **80s Pop Drums** pack (an optional 58 MB row in the Sound kit): **80s pop A-D** and **80s
gated** (a snare through a real 80s gated reverb), presets Darksynth, Midnight, Gated 80s, 80s pop, 80s machine and
80s roomy. A **Lo-fi / groove** section works on every kit: **Dust** (lo-fi on one knob: lower sample rate and bit
depth, tape saturation, a closing low-pass, vinyl crackle), **Swing** (the off-beat 16ths later, from a light swing
to the hard MPC shuffle; it follows the song's position) and **Humanize** (every note a little late and a little
softer or harder, at random). Presets **Dusty boom bap** (the Lo-fi kit) and **Bedroom tape** (the acoustic kit on a
worn tape). Stereo out.

![Diesl Drums](docs/screenshots/Diesl-Drums.png)

The **De-esser** is a new module (and the Diesl De-esser plugin): split-band, it turns only the hiss above Frequency
down while an S is over the threshold, by at most Range; Listen plays what it takes away.

### Modules and the Diesl plugins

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

![Diesl EQ](docs/screenshots/Diesl-EQ.png)

### CPU

Measured on a Ryzen 7 9800X3D, 48 kHz, 128-sample buffer, with an A2 capture (EVH 5150III):

| Chain | One core |
|---|---|
| Gate + amp + EQ | ~2.3 % |
| Every block on (incl. pitch, doubler, IR) | ~5.2 % |

Blocks that are switched off cost nothing.

### How the pitch shifter works

A time-domain splice shifter (`src/dsp/PitchShifter.*`), picked over phase vocoders by A/B renders of a real guitar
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

## Reaper

`reaper/scripts/new-synthwave-song`: the action **Diesl: New synthwave song** starts a song with the Diesl plugins
(warm 80s or darksynth): tracks on their presets, a gated reverb return, tape on the folder, tempo and a 4-bar MIDI
loop. Install notes in its README.

## Build

Needs CMake, Ninja and a C++20 compiler, plus the usual JUCE Linux packages (ALSA, JACK/PipeWire, X11, freetype).

```sh
git clone --recurse-submodules --shallow-submodules <repo>
cd diesl-audio
scripts/deploy.sh          # build, run the tests, install to ~/.vst3 and ~/.local/bin (ampstack, voxstack, bassstack)
scripts/deploy.sh voxstack diesleq   # only these plugins (the tests always run)
scripts/deploy.sh --release          # with link-time optimisation (slow)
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
VST3 everywhere, standalone apps for AmpStack, VoxStack and BassStack, AU on macOS (LV2 dropped 2026-11-26). Each run also runs the test suite and pluginval (VST3,
strictness 8). It does not run on every push (private repo, macOS minutes count ten times):

- **By hand**: Actions > Build > Run workflow, or `gh workflow run build.yml --ref <branch>`.
- **On a tag**: `git tag v0.3.0 && git push origin v0.3.0` also creates a draft GitHub release with the zips.

Each run uploads one zip per OS (`DieslAudio-<ref>-Linux.zip`, `-Windows.zip`, `-macOS.zip`) with `VST3/`,
`AU/` (macOS) and `Standalone/` inside: the run's page under Artifacts, or `gh run download <run-id>`.
The macOS builds are not signed or notarised yet, so macOS asks before opening them
(`xattr -dr com.apple.quarantine <bundle>` clears that).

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
