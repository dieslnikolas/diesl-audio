# Diesl Audio: the plugins in detail

What each plugin does and how to wire it in a host, beyond the short pages on
[diesl.cz/en/music](https://diesl.cz/en/music/). How the code is built: [developing.md](developing.md).

## AmpStack

![AmpStack](screenshots/ampstack-AMP.png)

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
- **Genre presets** with captures from the Sound kit, including L/R pairs for real double tracking
  (record twice, pan one take left and one right). Regenerate with `scripts/make-genre-presets.py`.
- Resizable UI (drag the corner), Tab cycles through the chain blocks, double-click a knob to reset it.

## VoxStack

![VoxStack](screenshots/voxstack-DE-ESS.png)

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

![BassStack](screenshots/bassstack-AMP.png)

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

![Diesl Synth](screenshots/Diesl-Synth.png)

![Diesl Synth preset menu](screenshots/Diesl-Synth-Menu.png)
**Diesl Drums** plays one real acoustic kit, instead of EZdrummer: **DRSKit 2.1** from DrumGizmo (a handmade DRS
kit with Paiste cymbals, 13 mics; CC BY 4.0, see [developing.md](developing.md#licensing)). The kit is not in the repo: **Download** on the page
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

![Diesl Drums](screenshots/Diesl-Drums.png)

The **De-esser** is a new module (and the Diesl De-esser plugin): split-band, it turns only the hiss above Frequency
down while an S is over the threshold, by at most Range; Listen plays what it takes away.
