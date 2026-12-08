# Sound kit: research and picks

The factory presets are built on free downloads from [TONE3000](https://www.tone3000.com): amp-head captures
(gear type *amp*, no cabinet inside), one drive pedal and cabinet IR packs, kept **separate** so the Cab block
does the speaker. A few optional full rigs (amp, cab and mic in one capture, #34) come on top, see "Full rigs" below. `plugins/ampstack/src/SoundKit.h` lists them, the Sound kit panel
links each download page, and `scripts/make-genre-presets.py` points the presets at files inside them by a
keyword from the file name.

Research done on 2026-11-28 (#21) on the site's own search sorted by *downloads, all time*, gear filter
amp / pedal / cab. Numbers are downloads / favourites on that day.

## Licence

Everything below is licence **T3K** unless marked otherwise. The TONE3000 terms say tones may not be packaged,
bundled or redistributed through other channels, and the API terms forbid preloading catalog content or
bundling it with a product without written permission. So AmpStack never ships the files: each user downloads
them (free account) and drops them onto the kit row. The presets only hold a reference (`@<folder>|<keyword>`).
Shipping a ready-made kit would need written permission from every creator and from TONE3000.

Only two candidates are CC BY (Klon Centaur Silver 2599, Two-Rock Studio Signature 5599). Whether the
redistribution clause of the terms still applies to them is not settled; they are not in the kit.

## In the kit

| Row | Pick | dl / fav | Why | Genres |
|---|---|---|---|---|
| Fender clean | [Fender Deluxe Reverb 1965 Hyper Accuracy](https://www.tone3000.com/tones/fender-deluxe-reverb-1965-hyper-accuracy-6289) (augctor) | 18,463 / 518 | An eleven-step ladder from CLEANEST to CRANCKED: real cleans that stay clean, then edge of breakup. Replaces the AC30 low-gain steps the cleans used before | blues / Mayer clean, indie, ambient |
| Vox AC30 | [Vox AC30S1 head-only 10-pack](https://www.tone3000.com/tones/ac30s1-head-only-10-pack-eq-neutral-55221) (kept) | 563 / 20 | Ten clearly named gain steps, chime to crunch. The top AC30 ([AC30 CH Hyper Accuracy+](https://www.tone3000.com/tones/vox-ac30-ch-hyper-accuracy-31267), 55,362 / 1,321) has 96 files named by knob settings: the next step once someone listens through it | brit pop, indie |
| Marshall Plexi | [Marshall 1959BJA](https://www.tone3000.com/tones/marshall-1959bja-76884) (rjcproductions) | 25,193 / 920 | The top plexi, LOW and HIGH inputs at 2-10, plus "Super Bowl settings" (Billie Joe Armstrong's signature head) | pop punk (Green Day), crunch, classic rock, lead |
| Marshall JCM800 | [Marshall JCM 800 2203](https://www.tone3000.com/tones/marshall-jcm-800-2203-1071) (arthm) | 67,973 / 1,520 | The most downloaded Marshall head, a gain ladder G1-G10. Replaces the single-file 2203 (195 / 4). The uploader credits Alexander Ribakov for the captures | pop punk (Blink), alternative, grunge, crunch |
| Orange | [Orange Rockerverb MK3 v2 (Canov+Arnold)](https://www.tone3000.com/tones/orange-rockerverb-mk3-v2-canov-arnold-1844) (servusjon) | 7,200 / 251 | Clean, Crunch, Rock and Higain captures (some with a TS808 or TI boost in front). Replaces Rockerverb 50 Standard (573 / 39) | pop punk, alternative, stoner |
| 5150 | [6505+ Gain Range Pack (High Gain)](https://www.tone3000.com/tones/6505-gain-range-pack-high-gain-29230) (ampspedalspickups) | 22,345 / 629 | Scooped and Mid Forward voicings at gain 1-10 each: tight rhythm with headroom to pick from. Replaces the EVH 5150 III head-only pack (1,732 / 59) | metal (Gojira), modern pop punk, alternative |
| Drive pedal | [Ibanez TS9 Tube Screamer](https://www.tone3000.com/tones/ibanez-ts9-tube-screamer-36827) (studioampcaptures) | 55,435 / 1,876 | The most downloaded pedal; Drive 0 is the classic clean boost that tightens a high-gain amp | metal, pop punk, blues lead |
| Jensen 2x12 | [1966 Fender Bassman 2x12, Jensen C12NA](https://www.tone3000.com/tones/1966-fender-bassman-cabinet-jensen-c12na-speaker-56792) (kept) | 3,520 / 138 | Still the best real Jensen 2x12 pack (42 files, five mics, four positions) | Fender and AC30 cleans |
| Greenback 4x12 | [Celestion Greenback, Marshall 1960TV 4x12, SM57](https://www.tone3000.com/tones/celestion-greenback-marshall-1960tv-4x12-sm57-45022) (kept) | 18,617 / 507 | The Marshall cab for the plexi, JCM800 and AC30 crunch | crunch, pop punk, brit pop |
| V30 4x12 | [Mesa OS 4x12 IR](https://www.tone3000.com/tones/mesa-os-4x12-ir-1612) (scottcorgan) | 87,247 / 1,775 | The most downloaded cab IR: one file, SM57 at the cap edge blended with an M160, already mix ready. Replaces Mesa OS V30 multi-mic (26,019 / 493) | metal, pop punk, alternative, Orange |

### Optional rows (2026-12-02)

Two more rows, optional (the kit counts as complete without them), each with one factory preset. Numbers from
the tone pages on 2026-12-02.

| Row | Pick | dl / fav | Why | Preset |
|---|---|---|---|---|
| Dumble ODS | [Dumble ODS #102 Ford Hyper Accuracy+](https://www.tone3000.com/tones/dumble-ods-102-ford-hyper-accuracy-30435) (slamminmofo) | 53,090 / 1,373 | The most downloaded Dumble-style amp by far and an *Amp Head* capture: 83 files across the clean and OD channels, named by setting (`..._OD_FORD_S`, `..._CLN_MAIN_S`, `_XS` the lighter models). The Two-Rocks (11,036 and 2,025 downloads) are a long way behind, and the SSS file says "CAB" | **Blues - Dumble Overdrive**: `OD_FORD_S` (the Robben Ford setting) through the Jensen 2x12 |
| Alnico Blue 2x12 | [Vox AC30 Mix Ready](https://www.tone3000.com/tones/vox-ac30-mix-ready-27468) (vulturized) | 50,301 / 698 | The AC30's own speakers (Celestion Alnico Blues), two already blended files ("VOX AC30 BLUE 1" and "2"). Five times the downloads of ['64 Vox AC30 Blue Alnicos 2x12](https://www.tone3000.com/tones/64-vox-ac30-blue-alnicos-2x12-xr-ir-pack-79866) | **Brit Pop - Alnico Chime**: the AC30S1 "historic chime" through `BLUE 1` |

Both presets still have their output at 0 dB: they get levelled like the rest once the files are downloaded
(see "Next"). A drop of `VOX AC30 BLUE 1.wav` anywhere on the panel lands in the cab row, not the AC30 amp row:
`kitItemForFile` only counts amp keywords on captures and cab keywords on IRs.

### Mic positions

- **Bassman 2x12:** `SM57 - Cap Edge`, as before.
- **Greenback 4x12:** `SM57 1.75in`, as before.
- **Mesa OS 4x12:** a single, already blended file, no choice to make.

These come from the earlier listening rounds. The new amps have not been played through them yet: a listening
pass after the download may move a preset to another file in the same pack (see "Next" below).

## Full rigs (#34)

Picked on 2026-12-02 by downloads and favourites, gear type *amp + cab* (`gear_type` amp_cab in the files), licence
T3K. The owner chose to let the numbers decide and listen later. All three are optional rows; each has one
ready-to-play preset with the Cab off (the capture holds its own cabinet and mic), levelled to -18 dB like the others.

| Row | Pick | dl / fav | Why | Preset |
|---|---|---|---|---|
| Clean | [Fender Super Reverb 1965 - Edge of Breakup - A2](https://www.tone3000.com/tones/fender-super-reverb-1965-edge-of-breakup-a2-88775) (amalgamaudio) | 242,773 / 3,446 | The most downloaded tone of any kind on the site. 4x10 CTS, R121 + R160 + U87 blended. One capture at the edge of breakup: 4 dB less into it plays clean and it breaks up when dug in | Blues - Full Rig Super Reverb |
| Crunch / punk | [Marshall Jcm800 + V30 1960](https://www.tone3000.com/tones/marshall-jcm800-v30-1960-87735) (flaviospanker) | 199,630 / 1,900 | The most downloaded Marshall full rig, ahead of the JMP-100 2203 / JCM800 Drive (71,736 / 956) and the Bluesbreaker crunch (59,961 / 1,715). Captured at gain 2: 6 dB more into it is the punk crunch | Pop Punk - Full Rig JCM800 |
| High gain | [Full Rig Peavey 5150 + Mesa 4x12](https://www.tone3000.com/tones/full-rig-peavey-5150-mesa-4x12-32868) (jpisoutoftune) | 134,793 / 2,916 | The most downloaded tone that calls itself a full rig, ahead of the 90s Dual Rectifier Red Modern (91,795 / 2,016). Five captures: no boost, Maxon OD808 or MXR Wylde in front, SM57 or SM58 on a Mesa OS 4x12 V30. The preset uses the OD808 + SM57 one | Metal - Full Rig 5150 |

Close calls for a later listening round: [Two-Rock SSS - Ultimate Clean](https://www.tone3000.com/tones/two-rock-sss-ultimate-clean-104093)
(58,805 / 972, a real clean where the Super Reverb is edge of breakup),
[Mesa 90s Dual Rectifier RI - Red Modern](https://www.tone3000.com/tones/mesa-90s-dual-rectifier-ri-red-modern-full-rig-87866)
(91,795 / 2,016) and [1964 VOX AC30 Top Boost - Edge of Breakup - A2](https://www.tone3000.com/tones/1964-vox-ac30-top-boost-super-twin-edge-of-breakup-a2-82521)
(100,067 / 2,492). All three picks are NAM A2 files (`SlimmableContainer`), which the bundled NAM core plays.

## Candidates that did not make it (yet)

Each would be one more row (the kit panel scrolls now), and these overlap the picks above.

- **Fender:** [Fender Twin Pack](https://www.tone3000.com/tones/fender-twin-pack-246) (37,781 / 993, only two
  bright files), [Fender Bassman 50 (0.5.2)](https://www.tone3000.com/tones/fender-bassman-50-0-5-2-1882)
  (30,987 / 942, 144 files), [1964 Princeton](https://www.tone3000.com/tones/1964-fender-princeton-46872) (2,164 / 86).
- **Vox:** [AC30 CH Hyper Accuracy+](https://www.tone3000.com/tones/vox-ac30-ch-hyper-accuracy-31267) (see above),
  [AC30TB BR Crunch BAL DI](https://www.tone3000.com/tones/vox-ac30tb-br-crunch-bal-di-1776) (5,782 / 251, one crunch).
- **Plexi:** [Emil Rohbe 67' Plexi](https://www.tone3000.com/tones/emil-rohbe-67-plexi-1030) (3,941 / 205).
- **JCM800:** [JCM800 Zakk Wylde Signature](https://www.tone3000.com/tones/jcm800-zakk-wylde-signature-1869) (19,825 / 635).
- **Orange:** [Dual Terror (0.5.2)](https://www.tone3000.com/tones/orange-dual-terror-0-5-2-1836) (17,408 / 510),
  [OR50 updated](https://www.tone3000.com/tones/orange-or50-updated-29158) (6,280 / 145).
- **Mesa Rectifier:** [Mesa Dual Rectifier 2025](https://www.tone3000.com/tones/mesa-dual-rectifier-2025-45026)
  (62,776 / 1,672, but described as a *preamp* capture), [Mesa Boogie Dual Rectifier](https://www.tone3000.com/tones/mesa-boogie-dual-rectifier-1868)
  (blast77, 15,296 / 513, three files). The next metal row if the 6505+ is not enough.
- **Mesa Mark:** [Mark IIC+](https://www.tone3000.com/tones/mesa-boogie-mark-iic-41228) (21,626 / 503, file names
  say "Combo", head-only not confirmed), [Mark V 18dBu](https://www.tone3000.com/tones/mesa-boogie-mark-v-18dbu-57410) (11,249 / 300).
- **5150:** [EVH 5150 III Stealth](https://www.tone3000.com/tones/app-evh-5150iii-stealth-100w-28245) (13,425 / 421),
  [Peavey 6505 (0.5.2)](https://www.tone3000.com/tones/peavey-6505-0-5-2-2014) (13,886 / 512, 190 files).
- **Bogner / Friedman:** [Bogner Uberschall](https://www.tone3000.com/tones/bogner-uberschall-ubernam-pack-1628)
  (16,637 / 508), [Friedman JA Teaser](https://www.tone3000.com/tones/friedman-jose-arredondo-teaser-hyper-accuracy-52652)
  (6,299 / 293), [Dirty Shirley Mini](https://www.tone3000.com/tones/dirty-shirley-mini-20w-tube-head-692) (3,579 / 235).
- **Dumble-style:** the Dumble ODS #102 Ford is now an optional row (above). Left: [Two-Rock SSS Clean BAL DI](https://www.tone3000.com/tones/two-rock-sss-clean-bal-di-4658)
  (11,036 / 419, file named "CAB", head-only not confirmed), [Two-Rock Studio Signature (DI)](https://www.tone3000.com/tones/two-rock-studio-signature-di-a1-conversion-5599)
  (CC BY, 2,025 / 81).
- **Pedals:** [TS808 Japan reissue](https://www.tone3000.com/tones/ibanez-ts808-japan-reissue-2003-30104) (18,423 / 693),
  [Klon Centaur Silver](https://www.tone3000.com/tones/klon-centaur-silver-2599) (CC BY, 11,321 / 380, one file),
  [Behringer Centaur](https://www.tone3000.com/tones/behringer-centaur-overdrive-klon-31368) (8,335 / 299),
  [ProCo Rat](https://www.tone3000.com/tones/proco-rat-26704) (26,262 / 789), [Pro Co RAT 2](https://www.tone3000.com/tones/pro-co-rat-2-45294) (10,468 / 399),
  [EHX Op-Amp Big Muff](https://www.tone3000.com/tones/electro-harmonix-op-amp-big-muff-37818) (14,649 / 621),
  [RR Red Fuzz](https://www.tone3000.com/tones/rr-red-fuzz-46529) (13,023 / 379, germanium Fuzz Face).
  Once the pedal block holds several slots (#4) a Klon, a Rat and a fuzz are the next rows.
- **V30 4x12:** [Celestion V30, 2002 Mesa 4x12, SM57](https://www.tone3000.com/tones/celestion-vintage-30-2002-mesa-boogie-4x12-sm57-45023)
  (58,134 / 1,351, 168 files by speaker and distance), [Mesa Oversized 4x12 V30](https://www.tone3000.com/tones/mesa-oversized-4x12-v30-84863)
  (86,054 / 1,428), [Marshall 4x12 V30](https://www.tone3000.com/tones/marshall-4x12-v30-ir-2129) (66,510 / 1,229, MD421 + R121 blends).
- **Greenback 4x12:** [UK Greenback, 1960TV, M201](https://www.tone3000.com/tones/uk-greenback-marshall-1960tv-4x12-m201-75087)
  (44,953 / 1,232, 72 files, same author as the kit's SM57 pack), ['71 Marshall Fullstack G12M/G12H](https://www.tone3000.com/tones/71-marshall-fullstack-g12m-g12h-greenback-xr-ir-pack-79862) (16,429 / 509).
- **Alnico Blue 2x12:** the Vox AC30 Mix Ready is now an optional row (above). Left: ['64 Vox AC30 Blue Alnicos 2x12](https://www.tone3000.com/tones/64-vox-ac30-blue-alnicos-2x12-xr-ir-pack-79866)
  (10,637 / 294).
- **Fender cabs:** the [Deluxe Reverb Mix Ready](https://www.tone3000.com/tones/fender-deluxe-reverb-mix-ready-27465)
  1x12 (104,109 / 1,188, Oxford speaker) and the [1971 Twin Reverb Oxford 12T6-10](https://www.tone3000.com/tones/1971-fender-twin-reverb-oxford-12t6-10-6046)
  pack (21,825 / 380) are the most downloaded, but not Jensens.

## Next

1. Download the new rows (the kit panel says which) and play every factory preset through them. Where a pick does
   not work, move the preset to another file in the same pack (the mic position too).
2. Re-level (#2). The presets on the AC30, the acoustic sim and the bass were levelled on 2026-11-28. The ones on
   the new captures still have their output at 0 dB until they are measured. With the kit downloaded:
   `AMPSTACK_KIT_FROM=~/Music/AmpStack build/plugins/ampstack/AmpStackTests_artefacts/Release/AmpStackTests > levels.txt`,
   then `scripts/make-genre-presets.py --levels levels.txt --relative`, then the same again for the presets that
   hit the limiter.

## Diesl Drums: 80s Pop Drums (2026-12-08)

The built-in Synthwave kit (synthesised) did not sound like the records, so Diesl Drums got an optional row with
real 80s drum machine samples. Searched 2026-12-08 for a free kit with a direct download (no login, no e-mail gate)
and terms that allow releasing music:

| Pick | Download | Licence | Why |
|---|---|---|---|
| [80s Pop Drums](https://www.musicradar.com/news/sampleradar-free-80s-pop-drums-samples) (Cyclick Samples, SampleRadar) | direct zip, 60,380,073 bytes | "use the samples in your music in any way you like - all we ask is that you don't re-distribute them" | Four kits (kick, snare, clap, hats, toms, crashes, ride) and 32 snares through real 80s gated reverbs, 16-bit 44.1 kHz stereo |

Not taken: SampleRadar's Classic synth-pop (280 MB, mostly synth loops) and Analogue drums (dry machines, not
80s); Goldbaby and Synthwave Dojo packs (download pages or an e-mail form); `geikha/tidal-drum-machines` on
GitHub (LinnDrum, DMX, 707, Simmons, but no licence: raw dumps of commercial machines).

Unpacked: `Drum Kits/` and `Gated Snares/` only (about 16 MB), the tempo loops stay in the zip, which is deleted.
The plugin maps the files per kit in `shared/modules/drums/SampleKits.cpp`; the rim pad plays the clap, kits
without their own crash or ride borrow kit C's and D's. 80s gated uses `80PD_GatedSnare-04` (a 0.4 s gate) with kit A's
kick and toms and kit D's hats and cymbals. Levelled with the real files: `DIESL_SAMPLE_KITS=<folder holding the
packs>` runs the level test.

## Diesl Drums: Drum Hardware, House and Techno (2026-12-08)

The built-in House kit (synthesised) sounded weak, so House and Techno got real drum machines. Searched 2026-12-08
among SampleRadar's house and machine packs (same licence sentence as above):

| Pick | Download | Why |
|---|---|---|
| 493 free hardware drum machine samples (SampleRadar) | direct zip `musicradar-hardware-drum-machine-samples.zip`, 252,193,632 bytes | One-shots of a Roland TR-8 (808 and 909 sounds) and a Jomox Airbase 99, 44.1 kHz 24-bit stereo, plus an Alesis HR-16b, a Drumbrute and a Nord Drum |

Not taken: "330 free retro house samples" (194 MB, more loops than hits, no toms or cymbals for a full kit).

Unpacked: `Hits/` only (all five machines, about 40 MB), the beat loops stay in the zip. **House TR-8**: Kick 01,
Snare 02, Clap 01, Rim 02, Closed Hat 01 / 03 (pedal), Open Hat 01, Toms 05 / 03 / 01, Crash 01 / 02, Ride 01 /
02 (bell), Cowbell 02 on the perc pad. **Techno Airbase**: Kick 02, Snare 01, Clap 01, Rim 01, Closed Hat 01 / 02,
Open Hat 01, Toms 06 / 05 / 01, Cymbal 08 / 02 (crashes), 07 / 05 (ride, bell), Perc 01.

## Diesl Drums: separate rim, clap and perc pads (2026-12-08)

GM 37 (C#) plays the rim (side stick), 39 (D#) its own **Clap** pad, and a **Perc** pad takes the GM percussion:
54 tambourine, 56 cowbell, 69 cabasa, 70 maracas, 82 shaker. The acoustic DRSKit has no clap, so 39 falls back to
its side stick; the built-in kits make a clap and a perc (a cowbell for the machines, a shaker for the soft ones).
