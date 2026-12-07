# Drum machine / keys: what exists before we build one

Issue #26 (from the #1 review, 2026-11-16): a drum machine, maybe keys later. This page is the "short look first"
the issue asks for. Checked 2026-11-29 on nikolas-cachyos (CachyOS, Reaper, yabridge).

## Verdict

**Do not build a drum machine or a keys instrument in diesl-audio.** Linux and Reaper already cover both well, much of
it is installed, and the rest is one `pacman -S` away. diesl-audio's strength is guitar and vocal processing (AmpStack,
VoxStack, the Diesl effects); an instrument would be a large new area (sample streaming, voice management, kit
formats, a pattern sequencer) that the tools below already do better. Revisit only if a concrete gap shows up in real
use that none of them fills.

Since then (2026-11-29) `main` got Diesl Synth, a small synth for pads, leads and bass (Serum stays the main one).
It is a synth, not a drum machine or a sampled keys instrument, so the lists below still hold.

**2026-12-02: the drums verdict is overturned.** The owner wants to stop using EZdrummer, so Diesl Drums was built: a
simple sampler with one free kit, the GM map and a page of pads (see the README). The kit picked:

- **DRSKit 2.1** (DrumGizmo, CC BY 4.0: free to use, also commercially, credit it where credits are listed). A
  handmade DRS kit with Paiste cymbals, "from jazz to rock", 13 mics (close, two overheads, two room). One 2.6 GB zip
  with a direct link, so the plugin can download it itself; JUCE's zip reader opens it (it stays under 4 GB). Each hit
  is a 13-channel float WAV listed in an instrument XML with a power value, which gives the velocity layers.
- Not picked: **CrocellKit** (CC BY 4.0, but 5.5 GB and a metal kit), **MuldjordKit** (a Tama kit for metal).
  Salamander Drumkit and the AVL Drumkits were not checked in depth: the AVL kits come as SF2 / SFZ with the mics
  already mixed, so there would be no overheads and room to turn.

## Already on this machine

| What | Kind | Notes |
|---|---|---|
| EZdrummer 3 (Toontrack, yabridge) | Acoustic drums + grooves | The best acoustic option there is; grooves, song track, Bandmate. |
| Geonkick (`geonkick-vst3`, `-lv2`) | Percussion synth | Native. Synthesized kicks, snares, hats, 16 kit slots; good for electronic drums. |
| Kickstart 2 (yabridge) | Sidechain ducking | Pumping for electronic tracks. |
| ReaSamplOmatic5000 (Reaper) | Sampler | Built in. One instance per pad, or several on one track with note ranges = a drum rack. |
| DrNine (chmaha JSFX) | 909-style drum synth | Native JSFX, zero setup. |
| Surge XT, Serum 2 | Synths | Cover synth keys, pads, basses, and synth drums. |
| TolerableTines, ChamberOrgan, Jexed (chmaha JSFX) | EP, organ, FM keys | Native JSFX, light. |

Reaper itself adds the parts a drum machine needs around the sound: the MIDI editor's drum mode (named notes, note
rows), step input, and ReaPack scripts for step sequencers.

## Worth adding (free, native Linux)

Drums:

- **Sitala** (decomposer.de) - simple 16-pad drum sampler, drag in a sample per pad; VST3/LV2 Linux builds from the
  website (not in the repos). The closest thing to "a drum machine program" for electronic and punk demos.
- **DrumGizmo** (`drumgizmo`, extra) - multi-sampled acoustic kits with mic channels; a free EZdrummer alternative.
- **AVL Drumkits** (`avldrums.lv2`, extra) - small, ready acoustic kits in one LV2; quick sketches.
- **Hydrogen** (`hydrogen`, extra) - standalone pattern drum machine; only useful outside Reaper (JACK), so lower
  priority.

Keys:

- **setBfree** (`setbfree`, extra) - Hammond organ + Leslie.
- **sfizz** (`sfizz-lv2`, extra) - SFZ player; with free libraries like the Salamander Grand Piano it gives a decent
  acoustic piano.
- **Decent Sampler** - free player with Linux builds and the Pianobook libraries (many free keys).
- **Dexed** (`dexed`), **Odin 2** (`odin2-synthesizer`) - FM keys and a further synth, both in extra.
- **Pianoteq** (paid, native Linux) - the best piano and EP on Linux if real piano ever matters.

## If something small is ever wanted here

The only diesl-audio-shaped gap is convenience in Reaper, not a new instrument: for example a Nikous toolbar action
that creates a drum track (Sitala or RS5k pads + Geonkick kick, routed and named), like the vocoder one-click setup.
That belongs in rig's Reaper toolbar scripts, not in the plugins.
