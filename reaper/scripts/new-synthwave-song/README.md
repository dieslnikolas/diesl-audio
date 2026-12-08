# Diesl: New synthwave song

A Reaper action that starts a synthwave song with the Diesl plugins. Pick a flavour:

- **Warm and nostalgic** (80s sunset): 100 BPM, A minor (Am - F - C - G); Diesl Drums *Midnight*, Diesl Synth
  *Summer chorus bass*, *Cruising pad*, *Golden hour keys*, *Night drive arp*, *Nostalgia lead*; Diesl Tape
  *Synthwave tape* on the folder.
- **Dark and hard** (darksynth, 80s action game): 118 BPM, F minor (Fm - Db - Eb - C); Diesl Drums *Darksynth*,
  Diesl Synth *Darksynth bass*, *Dark city pad*, *Hallway stab*, *Darksynth arp*, *Neon blood lead*; Diesl Tape
  *Horror VHS*.

It adds a folder at the end of the project with Drums, Bass, Pad, Keys, Arp, Lead and a **Gated reverb** return
(Diesl Reverb *Gated return*, fed from the drums), sets the tempo, and writes a 4-bar loop of MIDI from the edit
cursor: a beat, a driving eighth-note bass, held chords for the pad and the arp, offbeat stabs on the keys. The Lead
item is empty for your melody. One undo step; a plugin or preset that is missing is named at the end.

## Install

```sh
mkdir -p ~/.config/REAPER/Scripts/Diesl
ln -sf "$PWD/Diesl - New synthwave song.lua" ~/.config/REAPER/Scripts/Diesl/
```

Then in Reaper: Actions > Show action list > New action > Load ReaScript, pick the file. Needs the Diesl plugins
installed (`scripts/deploy.sh`) and found by Reaper's VST3 scan.
