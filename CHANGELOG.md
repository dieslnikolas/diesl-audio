# Changelog

## 2026-12-13

- `packaging/{linux,macos}/install.sh` end with a plain "Rescan the plugins in your DAW" (no Reaper / Logic hints); in the
  archives from the next build on. The macOS build 2026-12-13-a6a44b0 is published on diesl.cz and tagged.
- **macOS release, beta.** `.github/workflows/macos-release.yml` runs the new `scripts/build-macos-release.sh` on a
  GitHub runner: Apple Silicon only, VST3 + AU + the standalone apps, `-dead_strip` and `strip -x` (a plugin went from
  10.5 to 4.5 MB), an ad-hoc signature on every bundle, the tests, one zip per plugin. Not signed or notarised by Apple:
  the zips carry `packaging/macos/install.sh` (`sh install.sh` in Terminal) which installs for the user and lifts the
  download quarantine; the macOS README says so. First build 2026-12-13-a6a44b0, not tried on a real Mac yet.
  docs/release.md has a macOS section.

## 2026-12-12

- **Licence: AGPLv3.** `LICENSE` added and the README Licensing section decided (JUCE 8 is used under its AGPLv3
  option, so the plugins are AGPLv3, source = this repository at the release tag). Pull requests are not accepted, so
  the code keeps a single copyright holder. Before the repository went public the whole history was scanned for
  tokens, keys and passwords: none. Old commits still name the home server's tailnet address (out of the tree since
  2026-12-10, and in public certificate logs anyway) and home-directory paths in old presets; the history stays as it is.
- **About says AGPLv3.** The About box of every plugin (shared chrome, AmpStack, the chain plugins) names the licence and
  links the source repository.
- **Windows is out.** `.github/workflows/windows-release.yml` runs `build-windows-release.ps1` on a GitHub runner (free
  now that the repo is public, about 50 min) and uploads the zips and the installer. The first Windows release,
  2026-12-12-4a23797 (25 plugins, a 12.2 MiB installer, 235 tests pass on Windows), is live on diesl.cz and tagged.
  Not signed yet, so SmartScreen asks once (#41). Two fixes it took: `NOMINMAX` on Windows (windows.h's min / max
  macros broke NAM's resampler headers) and a test that expected `/` in a path.
- **Release tags.** Every published build gets a git tag named like its version; the first one, `2026-12-10-34d29a6`,
  is tagged. See docs/release.md.
- **Short README.** The README is now a page: what it is, the link to diesl.cz/en/music, the licence, bugs, how to build. The
  long one (plugin by plugin, tests, builds) moved to `docs/developing.md`.
  It also lists every plugin with a link to its page on diesl.cz.
- **Reaper script moved out.** "Diesl: New synthwave song" now lives in the owner's machine-setup repo with his other
  Reaper scripts; this repository holds the plugins only.
- **Repository tidy-up before going public.** The README's long tail split in two: `docs/plugins.md` (every plugin in
  detail, host routing, the drum map) and `docs/developing.md` (code layout, modules, CPU, the pitch shifter, build,
  tests, releases and CI, licence details; about 130 lines instead of 320, with the stale bits fixed: 25 plugins pass
  pluginval, not four; CI is off only while the repo is private; the pitch shifter lives in `shared/modules/pitch`).
  The unused LV2 URIs (old music.dieslnikolas.cz domain, LV2 is gone since 2026-11-26) are out of the CMake files.
  The pitch A/B render test no longer defaults to a file in the owner's home: it needs `AMPSTACK_PITCH_DI` and says so.
  The drum machine research note moved to the owner's notes.

## 2026-12-09

- **Installing and updating.** The Linux zips carry `install.sh`: it puts the VST3 into `~/.vst3` and the standalone
  apps into `~/.local/bin` with an app menu entry, no root; running it from a newer download updates, `--uninstall`
  removes (presets and sound kits stay). On Windows `scripts/package-plugins.py` also builds an installer (Inno
  Setup: pick the plugins, all ticked; VST3 into Common Files, apps into Program Files with Start menu entries; a
  newer one updates in place). Releases do not need GitHub: `scripts/build-linux-release.sh` builds the portable
  Linux set in an Ubuntu 24.04 container, the Windows set is built by hand on a Windows PC, and
  `scripts/publish-downloads.sh --from <dir>` puts either on the server (docs/release.md). macOS is parked in CI.
  `scripts/build-windows-release.ps1` is the Windows twin of `build-linux-release.sh` (build, tests, zips and
  installer), not run on Windows yet. Publishing (server, diesl.cz) moved out of this repo into diesl-web, which is
  private: this repo should hold nothing about the home server once it goes public. The first local Linux
  release (Ubuntu 24.04 container, 20 min from scratch, 235 tests) is live on diesl.cz as 2026-12-10-34d29a6. The GitHub workflow is disabled (private
  repo, paid minutes); the first Linux set is live on diesl.cz.
- **Downloads for Linux.** Each CI build (Actions > Build, Linux only unless you pick "all"; a v* tag builds all
  three) now also packs every plugin into its own zip (VST3, plus the standalone app where there is one, stripped,
  under one `Diesl Audio/` folder with an install README) and runs pluginval on every plugin, not just four.
  `scripts/publish-downloads.sh` puts a run's zips on the server, and the next diesl-web deploy puts them on the
  download page, which merges the ticked plugins into one zip in the browser. Windows and macOS follow later.
- **Diesl Mix and Space see only their own DAW.** Every plugin now tells the others which process (host) it runs
  in, so with two DAWs open on one machine Diesl Mix no longer lists or steers the other DAW's tracks, and Space no
  longer offers them as a source.
- **Fix: loading a project restores every switch.** A host could leave an on/off switch at an in-between raw value
  that loading the project did not put back (pluginval found it in BassStack). AmpStack already handled it; now
  every plugin does.
- **Fixes:** your own Diesl Synth presets saved before per-oscillator unison keep Osc 2's unison and detune (the
  preset list upgrades them like projects), and the two downloaded drum packs (80s pop, TR-8 / Airbase) can download
  at the same time instead of one blocking the other.
- **Diesl Drums: Dust, Swing and Humanize.** A new **Lo-fi / groove** section under the pads, for every kit. **Dust**
  is lo-fi on one knob: lower sample rate (to about 11 kHz) and bit depth (to 8 bits), soft tape saturation, a closing
  low-pass, vinyl crackle and hiss. **Swing** moves the off-beat 16ths later while the DAW plays (about 67 % is the
  triplet shuffle, 100 % the hardest); **Humanize** plays each note up to 15 ms late and up to 15 % softer or harder,
  at random. New presets **Dusty boom bap** (the Lo-fi kit) and **Bedroom tape** (the acoustic kit on a worn tape).
- **Library: guitar gear in its own folders.** Guitar amps and cabs now live in `Amps/Guitar` and `Cabs/Guitar`, next
  to `Amps/Bass` and `Cabs/Bass`. AmpStack moves the packs that sat loose in `Amps` and `Cabs` on its first start;
  presets and saved projects that point at the old place still find their files. The storage manager lists the bass
  packs too. (Nothing vocal is downloaded, so there is no Vox folder.)
- **Diesl Synth: oscillators on / off, unison per oscillator, twelve LFO-driven 80s presets.** Each oscillator has an
  ON switch (it fades, no click) and its own **Unison** (now up to 8 copies) and **Detune**, so a clean Osc 1 can sit
  under a supersaw Osc 2; Width stays in Voices for both. Projects saved before keep their sound (Osc 2 takes the
  old unison and detune). New Synthwave presets where the LFOs do the work: **Juno PWM strings**, **Prophet brass**,
  **Rain city lead**, **Rain city pad**, **Oberheim sweep**, **Tremolo keys**, **Filter LFO bass**, **PWM bass**,
  **Sample and hold**, **String machine**, **Nostalgia lead**, **Sweeping table pad**, all levelled. The window is
  1500 px wide, so the oscillators fit their seven knobs.

## 2026-12-08

- **Diesl Drums: C# rim, D# clap, a Perc pad, real House and Techno machines.** The rim (C#, GM 37) and the clap
  (D#, GM 39) are two pads now; a new **Perc** pad plays tambourine / cowbell / shaker (GM 54, 56, 69, 70, 82). The
  pads sit in two rows of six. The **House** and **Deep house** presets play a real **Roland TR-8**, new **Techno**
  and **Warehouse** presets a **Jomox Airbase 99**, both from SampleRadar's free hardware drum machine pack (an
  optional 252 MB row in the Sound kit). **Ambient** is now **Ambient earthy**, and **Ambient space** is new (every
  hit floats in a huge bright space; presets **Universe** and **Deep space**).
- **Diesl Drums: real 80s kits for synthwave.** Five new kits from the free **80s Pop Drums** pack (Cyclick
  Samples via MusicRadar, an optional 58 MB row in the Sound kit): **80s pop A-D** (four drum machines) and **80s
  gated** (a snare through a real 80s gated reverb). Each hit's stereo is split into close and overheads and gets a
  short room, so the Overheads, Room and pad knobs work as on every kit. **Darksynth** and **Midnight** now use
  them; new presets **Gated 80s**, **80s pop**, **80s machine**, **80s roomy**. All levelled to the other kits.
- **Diesl Synth: live pictures in every section.** The oscillators squeeze with Octave / Semi and show their detuned
  copies drifting as they beat (Fine, Unison); the filter shows its curve and where the envelope moves the cutoff;
  both envelopes show their shape with a dot that follows the newest note; the LFOs run along their shape; Voices
  shows the unison copies across the stereo field and a light per playing voice; Effects shows the chorus wobble,
  the echoes falling away and the room's tail.
- **Sound kit button gone from the headers.** It lives in the main menu (with how much is downloaded); a red dot on
  the menu button says when something the presets need is missing.
- **One look for every plugin** (`docs/UI.md`). Every Diesl window now has the same frame: the header with the
  plugin name, its actions, **CPU / RAM / LAT**, **IN and OUT gain with meters** (new in the single plugins, -24 to
  +24 dB; the Synth and Drums have OUT only) and the **main menu** on the right with the same **Links** in every
  plugin (its page on diesl.cz, all plugins, the changelog, GitHub, report a problem), the library folder and About.
  A new **footer** says what the control under the mouse does, at once and in full, and shows the sample rate,
  plugin and version. AmpStack, VoxStack and BassStack got the footer and the shared Links too.
- **Diesl Synth: a step pattern for the arp, clicked in a grid.** 16 steps (Steps sets how many play); click a step to
  cycle Note, Accent (louder) and Rest, drag to paint, right-click for a rest. The bars show the gate length, the
  step that plays lights up. A rest waits in the note order, so the chord still climbs in turn. New preset
  **Outrun gallop arp** (the galloping 16ths, accents on the beat). The page is laid out again: the arp sits next to
  the oscillators, Sub / Noise moved down to the filter row, no empty boxes.
- **Reaper action "Diesl: New synthwave song"** (`reaper/scripts/new-synthwave-song`). Pick warm and nostalgic
  (100 BPM, A minor) or dark and hard (darksynth, 118 BPM, F minor): it adds a folder with Drums, Bass, Pad, Keys,
  Arp, Lead and a gated reverb return, every track on its Diesl plugin and preset, Diesl Tape on the folder, and a
  4-bar loop of MIDI to play at once (beat, bass, chords, arp chords; Lead left empty). Not run in Reaper yet.
- **Diesl Reverb: Gate, the 80s gated reverb.** Each hit opens the tail and it stops dead the Gate time later
  (Off by default; 200-400 ms on a snare). The picture shows the cut. Presets **Gated snare**, **Gated toms** and
  **Gated return** (an FX return for the snare send). The Gate is in every plugin with the Reverb, AmpStack too.
- **Diesl Drums: a Lo-fi kit**, made in the plugin like the other electronic ones: soft boomy kick, boxy snare,
  dark hats, everything through 10 bits and a lower sample rate like a sampled record, in a small dark room.
  Presets **Lo-fi** and **Dusty tape** (darker, squashed, hats far back). Both levelled with the other kits.
- **Diesl Tape: two Synthwave presets.** Synthwave tape (light 80s tape glue for the synth bus or the mix) and
  Horror VHS (a chewed-up tape, dark and warbling, for menace).
- **Diesl Synth: an arpeggiator.** Hold a chord and the ARP section plays its notes one after another in the
  song's tempo: Up, Down, Up-down, Random or As played, 1/4 to 1/32 (with triplets), over 1 to 4 octaves, a Gate
  for short plucky or touching notes (at 100% Legato slides between them), and Hold to keep the pattern going
  after you let go. Every note starts on its own sample. Turning the arp off with keys down plays them as a chord
  again. New presets built on it: **Night drive arp** and **Darksynth arp** (Synthwave), **Starlight arp**
  (Ambient). The window is a little wider to fit the ARP box.
- Diesl Synth sounds the same after every reset: the random start phases used to carry over from whatever played
  before, so one preset could measure 5 dB apart depending on the one before it.

- **Diesl Synth: the full Synthwave library, 59 presets** (#39). The 37 Synthwave presets written for #39 and
  split off at review are in (Neon pad, Strings 1984, Gated pad, DX keys, Glass EP, Reed lead, PWM lead, Dotted
  pluck, Rolling bass, Neon riser, ...), plus nine new ones in two directions: **warm and nostalgic** (Cruising pad,
  Golden hour keys, Nostalgia lead, Summer chorus bass) and **dark and hard**, darksynth for 80s action-game
  soundtracks (Darksynth bass, Neon blood lead, Hallway stab, Acid panic, VHS terror). All levelled to -20 dB RMS;
  the test asks for at least 45 presets per style and 4 in every category.
- **Diesl Synth: Ambient and Lo-fi get their full libraries too, 50 presets each** (#39): the 37 Ambient (Tide
  pad, Halo choir, Crystal bells, Kalimba drift, Ocean wash, ...) and 39 Lo-fi presets (Felt piano, Worn EP, Tape bass, Rain on glass, Vinyl hiss,
  ...) from the same #39 run. About 160 presets in all, still sorted Style > Category > preset.
- **Diesl Drums: Darksynth and Midnight presets** on the Synthwave kit: Darksynth hard and crushed in a tight room,
  Midnight softer and warm in a long plate.
- Nobody has listened to the new presets yet: levels are measured, the sound is not checked by ear.

- **One Sound kit for every plugin that needs downloads.** The Sound kit was AmpStack's alone. Now every plugin with
  files to fetch has a **SOUND KIT** button in its top bar (red with "x/y" while something required is missing) and
  the same window: Download, Download all, Open folder, Check, drag and drop. Each plugin lists only its own items:
  AmpStack its amps, cabs and spaces, BassStack its bass captures and cab, VoxStack and Diesl Reverb the real
  spaces, Diesl Drums the acoustic kit. The TONE3000 sign-in is shared by all of them (`Tone3000.settings`, taken
  over from AmpStack's settings once), so signing in once is enough.
- **Diesl Drums: three new kits made in the plugin, nothing to download.** House (909-style punchy kick, clap,
  tight hats), Synthwave (big gated-reverb snare and toms, 80s machine) and Ambient (soft, dark, roomy, in the Low
  Roar direction). Pick the kit in the kit row; the acoustic DRSKit stays as before and is downloaded in the Sound
  kit. New presets: House, Deep house, Synthwave, Outrun, Ambient, Low roar.
- **Diesl Drums: the usual drum map, named.** Kick 36, snare 38, clap 39, hats 42 / 44 / 46 and so on (General
  MIDI). Every pad shows its notes by name (C2 36, D2 38, ...), and the new note setting moves the whole map up an
  octave or two (kick on C3 = 48 or C4 = 60) for hosts and pattern tools that start there.

## 2026-12-07

- **TONE3000 downloads stick the first time.** A download that broke off was saved as if it were whole (the
  capture then failed to load and had to be downloaded again), and a connection that dropped on a short file was
  reported as "TONE3000 answered 200" without another try. Now every file is checked before it counts (its size,
  and a capture must be whole JSON), a dropped or busy download gets three tries, and one failed model no longer
  stops the rest: the message names each one that failed and why. Files are written as hidden `.part` files until
  they are whole, so a run cut short leaves nothing the library would take for a capture. A model that is already
  there in one piece is not fetched again.
- **TONE3000 window knows what you have.** The "in library" mark reads the downloads' manifests, so tones in the
  Sound kit's folders count too, a partial download shows as "3 of 10 in" instead of looking complete, and Download
  on a tone you have in part fills the same folder instead of starting a copy. The list shows the size on disk, the
  preview the size of each model and the total (asked from TONE3000's file host without downloading).
- **Connecting TONE3000 is guided.** Without a key the window shows four steps: open tone3000.com/settings, copy the
  Publishable key, paste it (Paste button), Save and sign in, which also checks the key. A dot in the top bar shows
  the state (no key, not signed in, signed in, problem), the **?** button opens the steps again, and sign-in errors
  say what to do (wrong key, no connection, expired code, declined).
- **Sound kit: Download all.** One button downloads every TONE3000 item that is missing or incomplete, one after
  another, with progress, skipping what is there and going on past a failure (named at the end; press it again to
  retry). Without a sign-in it opens the TONE3000 window on its connect steps. Rows show their size on disk.
- The Storage tab no longer leaves the tone list and the search box showing under it.

- **Diesl Mix in Reaper:** the group input showed up as plain stereo, so routing the groups to 3-10 could not work. It
  now has its 8 channels (declared as 7.1) and refuses a mono / stereo layout there.
- All open factory branches merged into `main` and installed locally; **the tests were not built or run**. Where two
  branches did the same thing they were joined by hand: one Sound kit scroll, five tabs in the TONE3000 window
  (Storage next to Favourites and Downloaded), and one publisher to the shared registry, which now publishes level
  and band levels from the audio thread. An IR file dropped on the Sound kit is never taken for an amp.

## 2026-12-02

- **Diesl Space**: the sidechain hints (the plot's "No source on the sidechain" and the Amount help) name the
  Reaper action **Side > Make room (Diesl Space)** that sets up the 3/4 send, the way the Vocoder names its own.
- **AmpStack Sound kit scrolls**: the kit's rows sit in a scroll area now, so the last row (Minster) no longer hides
  under the Show at start / Done bar and the kit can grow further. A file dragged near the list's top or bottom edge
  scrolls it.
- **AmpStack: full-rig captures in the Sound kit** (#34). Three optional rows, each the most downloaded free
  full rig on TONE3000 for its job (amp, cabinet and mic in one capture): **Fender Super Reverb 1965** (clean),
  **Marshall JCM800 + 1960 4x12 V30** (crunch / punk) and **Peavey 5150 + Mesa 4x12** (high gain). Each has a
  ready-to-play preset with the Cab off, levelled like the others: **Blues - Full Rig Super Reverb**, **Pop Punk -
  Full Rig JCM800**, **Metal - Full Rig 5150**. A file dropped anywhere on the panel goes to the full-rig row when its
  name says so, not to the amp head or the cab of the same name.
- **AmpStack: the Sound kit panel scrolls**, so the kit can grow past what fits on screen. Opening it scrolls to the
  next missing item, and dragging a file near the list's edge scrolls it.
- **AmpStack: Storage tab in the TONE3000 window.** It lists your TONE3000 downloads largest first with the size of
  each, the total, and an IN USE badge on the packs that a preset, a favourite or the files playing now use.
  **Remove unused** shows the space it frees and asks first, naming every pack it deletes (title, folder, size);
  packs in use and your own captures are never touched. It works without signing in.
- **TONE3000 window extras** (AmpStack, #9): **Favourites** and **Downloaded** tabs, a **Favourite** button on a
  tone, a gear filter (amps, full rigs, pedals, cabinet IRs), paging for long lists, the tone's picture, download and
  favourite counts, **Sign out**, and an "in library" mark on tones you have already downloaded. The menu's TONE3000
  link and the library's "Get more" link open the window instead of the browser.
- **Every Diesl plugin shows up in the shared registry**: each module plugin (Diesl Comp, EQ, ...) and VoxStack and
  BassStack tell the other Diesl instances their track name, a group (Drums, Bass, Guitars or Vox), their output
  level and a 16-band spectrum, ten times a second. Pick the group in a module plugin's top bar, or in VoxStack's and
  BassStack's menu under "Group in Diesl Mix"; it is saved with the project, and VoxStack starts as Vox, BassStack as
  Bass. Another instance (Diesl Mix, next) can set an instance's gain or bypass it; those are not saved with the
  project. AmpStack does not take part yet.
- **Diesl Mix: groups from tagged tracks.** A new **Groups from** menu: Buses 3-10 (as before) or **Tagged tracks**,
  where Diesl Mix takes its groups from the Diesl plugins tagged Drums, Bass, Guitars or Vox, with no group buses
  and no routing. It lists the tracks in each group, shows the group's level, share and spectrum (and the clashes)
  from them, and its group gain knobs set the gain on those tracks. The tracks stay on the master as they are;
  tilt and dip need the buses. Moving a track out of a group, turning Diesl Mix off or removing it puts its tracks
  back at 0 dB. The plugins tag themselves once publishing to the registry is in.
- **Diesl Synth: the preset menu is Style > Category > preset** (#39). Ambient, Synthwave and Lo-fi each open as a
  submenu with Pads, Keys, Leads, Plucks & arps, Bass and Textures & FX (Ambient > Pads > Warm pad), with a tick along
  the way to the current one; the other plugins' preset menus stay as they were. The 40 presets keep their names, so
  saved projects still find them; Glass drift and Neon pluck had their levels touched up.
- **Diesl Drums** (new instrument, replaces EZdrummer): one free real kit, **DRSKit** from DrumGizmo (Paiste
  cymbals, CC BY 4.0). **Download** on the page fetches it into the library (`Music/AmpStack/Drums`, 2.6 GB; a broken
  download goes on where it stopped) and loads it. Plays the **General MIDI drum map**, so Reaper MIDI items and GM
  grooves play without remapping; velocity picks among the recorded hits with round robin, the closed hat and the pedal
  choke the open one. A pad per piece (level, pan, tune, decay, on/off; click to play), Overheads and Room knobs, and
  the kit bus: EQ, Drum Bus and Reverb. Presets Natural, Dry and tight, Punk rock, Punk room, Indie, Indie dry, Ballad
  and Ballad brushes feel, all at the same loudness.
- **Diesl Synth: 33 new presets**, simple and ready to use in a song: 11 **Ambient** (Warm pad, Dark drone, Shimmer
  swell, Breathing choir, Slow strings, Sine bells, Frozen air, Organ haze, Soft echo pluck, Sub drone, Evolving
  glass), 11 **Synthwave** (Outrun bass, Night drive lead, Juno pad, Brass stab, Neon pluck, Retro sub bass, Hero
  lead, Poly sweep, Saw chords, Dream keys, Square arp) and 11 **Lo-fi** (Dusty keys, Tremolo piano, Wobbly pad,
  Cassette lead, Muffled chords, Soft bass, Bedroom pluck, Warped organ, Vinyl choir, Toy box, Night keys). Every
  preset except Init is levelled to the same loudness (within 3 dB), so switching does not jump; the older ones were
  levelled too.
- **Sound kit scrolls** (AmpStack): the rows sit in a scroll area, so the kit can grow without the last rows hiding
  under the Done bar. Opening the panel scrolls to the next missing item, and a drag near the list's edge scrolls it.
- **Two more optional kit rows** (AmpStack): the Dumble ODS #102 Ford amp head and the Vox AC30 Mix Ready IRs
  (the AC30's Alnico Blue 2x12), each with a preset: **Blues - Dumble Overdrive** and **Brit Pop - Alnico Chime**.
  Why these two: `docs/sound-kit.md`. Their output is not levelled yet (needs the downloads).
- **Diesl Space: Source picker.** Next to the sidechain (3/4, still the default) Space can make room for another Diesl
  plugin picked by its track's name, with no send to route. That plugin shares only how loud it is in each band, and
  Space dips this track there; while it is silent or removed, nothing dips. The pick is saved with the plugin. For
  this, every Diesl plugin now shows itself to the others in the shared registry (track name, output level, 16 band
  levels).

## 2026-12-01

- **Website** (#37): the plugins' website link (About, header) points to https://diesl.cz now. The LV2 URIs keep
  the old host, so LV2 hosts still see the same plugins.
- **Faster builds** (#36, second step): the 20 Diesl plugins share one compiled copy of the shared code instead of
  compiling it 20 times. A clean build of them went from 465 s to 338 s, and a change in a core header such as
  `EffectModule.h` rebuilds them in 11 s instead of 108 s. ccache is used when it is installed. AGENTS.md says which
  `scripts/deploy.sh` command to use when.
- **TONE3000 window** (AmpStack, #9): sign in once with your free TONE3000 account, browse Trending or search, and
  see a tone's creator, gear, licence in plain words and its models. **Try** downloads one model and plays it right
  away, **Download** fetches every model into the library. The Sound kit's Download opens the window on its tone and
  the files land in that row's folder. Without a built-in key it asks for the key of your own TONE3000 API app.
- **Shared registry groundwork**: Diesl plugins can now see each other inside one host (name, group tag, level,
  a 16-band spectrum) and send each other commands (gain, bypass), without locks on the audio thread. No plugin uses
  it yet; Diesl Mix listening to tagged tracks instead of group buses comes next. On macOS the table lives in `/tmp`, so every plugin finds the same one.
- **Diesl Mix: tilt and dip.** Each group has a **tilt** (around 1 kHz: up is brighter, down is darker), and the whole
  mix one more before the limiter. A **dip** cuts one group (pick it in the menu) at one frequency, so the group it
  clashes with comes through there; **Dip the clash** points it at the worst clash the page found (the group that
  should give way, at its frequency, 3 dB deep) and the spectrum shows it as a dashed line. New preset Vocal space.

## 2026-11-29

- **Diesl Mix** (new plugin, #25): one plugin on the master that shows the whole mix per group. Route the group buses
  to its channels 3/4 (Drums), 5/6 (Bass), 7/8 (Guitars) and 9/10 (Vox); the rest stays on 1/2. It overlays the
  groups' spectra, shades and names the worst clash ("Guitars and Vox clash around 2.4 kHz"), lists each group's level,
  peak and share, gives each group a gain knob and ends in the master limiter (Input, Ceiling).
- **BassStack** (new plugin, VST3 and standalone `bassstack`): a real bass rig instead of a guitar pitched down. Gate,
  Octave (the Pitch shifter an octave down), Compressor, **Bass Drive** (grit only above a crossover, the lows stay
  clean), **Bass Amp** (a NAM bass amp capture and a bass cab IR, with the clean DI from before the Drive blended in
  parallel and its own low and high cut on the amp side; the DI waits for the capture's latency, which is reported),
  EQ and the safety Limiter. Presets Punk rock, Indie, Ambient, Synthwave, Fingers DI and Slap, levelled to the same
  loudness. The tuner is on T like in AmpStack.
- **Bass presets**: Compressor Bass fingers, Bass pick, Bass slap; EQ Punk pick bite, Indie round, Synthwave sub.
- **Sound kit**: optional bass rows - Ampeg SVT-CL and SansAmp Bass Driver captures (under `Amps/Bass`) and Ampeg
  8x10 cab IRs (`Cabs/Bass`), free on TONE3000 (T3K licence, downloaded, never shipped).
- **Diesl Space** (new plugin, #24): makes room for another track, like Trackspacer. Send the vocal (or the kick) to
  its sidechain, channels 3/4; wherever that source is loud right now, this track (the guitar bus, the bass) dips at
  those frequencies, only as much as the source asks for, and comes back between the phrases. One **Amount** knob,
  plus Range (the deepest dip), Speed and Low / High (bands outside never dip). The picture shows the source per band
  and the dip as a curve, or how to route the source when none is heard. Presets Guitars under vocal, Keys and synths
  under vocal, Music under voice-over, Bass under kick, Reverb under vocal, Gentle room. Its own plugin, so Diesl EQ
  stays a plain EQ.
- **Diesl Drum Bus** (new plugin): the drum bus in one place, for your own recordings, Serum or any drum plugin.
  A transient shaper (Attack and Sustain, louder or softer; it follows the shape of a hit, not its level, so ghost
  notes and accents get the same and a steady sound does not move), Low for the kick (with less box and no rumble)
  and Sub, a parallel smash (the Comp's FET) with Mix, Tape's Warmth with Drive, and a clipper that shaves only the
  peaks. **Punch** turns more attack, smash, low end and drive up at once. Presets Punk room smash, Indie tight,
  Lo-fi squash, Synthwave 80s bus and Ambient soft.
- **Diesl Synth**: our own small synth, for pads, leads and synthwave bass (Serum stays the main one). Two
  oscillators - saw, square (Shape is the pulse width), triangle, sine or a **wavetable** (Analog: sine to square,
  Vowel: oo-ah-ee, Sweep: a resonant peak moving up, Organ: drawbars; Shape moves through it) - plus a sub an octave
  down and noise. One filter (low-, high- or band-pass) with resonance, drive, key tracking and its own envelope; a
  loudness envelope with velocity; two LFOs on pitch, cutoff, shape, volume or pan, free or synced to the tempo;
  unison up to 4 with detune and width; 8 voices, or Mono / Legato with glide. The Chorus, Delay and Reverb are the
  same as the Diesl plugins'. Presets Init, Synthwave lead, Synthwave bass, Ambient pad, Glass drift, Indie keys and
  Punk-friendly bass. Tested: in tune within a cent, no clicks on note on / off or when a voice is stolen, true
  silence after the release, no allocation while playing.
- **Fix: a rare NaN or click in Reverb, Doubler, Chorus and Tape.** A delay read that landed exactly on the wrap
  took the value just past the end of the buffer; once in a while that was garbage, and in the Reverb it stayed in
  the tail until the next reset (VoxStack's Backing vocals wide went silent this way).
- **Drum machine / keys: no build** - a look at what exists on Linux and in Reaper (EZdrummer 3, Geonkick, RS5k,
  Sitala, DrumGizmo, setBfree, sfizz, Pianoteq, ...) says the tools already cover it; the list and the reasons are in
  `docs/research/drum-machine-keys.md`.

## 2026-11-28

- **New sound kit** (AmpStack, #21): the factory presets moved to the most downloaded head-only captures on
  TONE3000 - Fender Deluxe Reverb 1965 for the cleans and blues, Marshall 1959BJA plexi (with Billie Joe's "Super
  Bowl" settings for Green Day), Marshall JCM800 2203 as a gain ladder for pop punk and grunge, Orange Rockerverb MK3,
  Peavey 6505+ for metal and the modern wall, an Ibanez TS9 as the boost in front of it, and the most downloaded
  Mesa 4x12 V30 IR. The AC30 pack, the Bassman 2x12 and the Greenback 4x12 stay. Why each one, what else was
  considered and the licence: `docs/sound-kit.md`. The new items need a download (the Sound kit panel lists them:
  10 items to get); the old folders stay where they are and are no longer used.
- **Sound kit panel** fits more rows: when they get tight, a row shows its title and details on one line.
- **TONE3000 groundwork** (#9): AmpStack can talk to the TONE3000 API (sign-in, browse, download into the library);
  the window that uses it comes next. Building on Linux now needs the libcurl headers.
- **Pedalboard in the PEDAL block** (AmpStack, #4): three pedal slots in series (boost, drive, fuzz), each with its
  own capture, on/off, Drive and Level, still one tile in the chain strip. The page shows them side by side like
  pedals on a board; click one to select it, and the library's PEDALS tab, Browse and the arrows load into it
  (Remove empties it). Presets and projects store every slot; an older preset's single pedal lands on slot 1.
  The reported latency counts only the pedals that play (a pedal switched off, or the whole board off, adds
  nothing), a project saved before the board opens with slots 2-3 empty, and the sound-kit check also reads the
  presets' second and third pedal.

## 2026-11-27

- **Warm lead and Warm dry** (VoxStack): a warm vocal without the mud. A little more Low (the chest), the low mid at
  330 Hz cut only while it builds up (a dynamic band: up to 6 dB close to the mic, less further away), Tube
  saturation half blended, Opto compression, the presence lower than Pop lead's and the top a little darker. Measured
  on a muddy close-mic test voice: 1.5 dB less 250-450 Hz against the voice's body than Pop lead.
- **VoxStack has a sidechain input** (channels 3/4): its Vocoder can play a synth now (carrier Sidechain synth), not
  only the Diesl Vocoder. The compressor in VoxStack does not listen to it.
- **Vocoder setup hint**: with the Sidechain synth carrier the picture says whether a synth is heard on 3/4, and if
  not, how to get one there - in Reaper, Side > Vocode with a synth (Nikous toolbar, in rig) makes the synth track
  (Serum 2), the routing and the vocoder's settings in one click.

## 2026-11-26

- **VST3 only** (and AU on macOS): LV2 is gone, every host in use takes VST3. Standalone apps stay only for AmpStack
  and VoxStack (`ampstack`, `voxstack`); the small Diesl plugins are plugins only. Fewer targets to build and install.

## 2026-11-25

- **Diesl Tape, take two**: new **Warmth** (the glow of a record or a reel: head bump around 100 Hz, body in the low
  mids, softer highs, a gentle squeeze and mono lows; measured: +4.6 dB at 100 Hz against 1 kHz at full warmth) and
  **Crackle** (vinyl clicks and surface noise, about -35..-15 dB). New presets Vinyl warmth and Old record. Its page
  shows the reels turning with the wobble, the tape's tone curve and the pitch wobble over time.
- **Pictures for Chorus, Bitcrush and Pitch**: Chorus shows the stage and both sides' LFO live, Bitcrush what it
  makes of a sine wave, Pitch the interval on a ladder of semitones with the glide and the dry / shifted balance.
- **Reverb**: one picture - the tail, the ducking and the EQ curve on top of each other.
- **Acoustic sim, take two**: the synthetic body IRs did not sound acoustic, so Sim Dreadnought and Sim Parlor are
  gone (Sim 12-string stays). The new presets Acoustic - Sim AC-3, Sim AC-3 Strummed and Sim AC-3 12-string play a
  NAM capture of a real acoustic simulator (Zoom AC-3 into a Boss Acoustic Singer, miked), a new optional item of
  the Sound kit (Amps/Acoustic Sim Zoom AC-3 (full rig), from TONE3000). Their levels get matched once the capture
  is downloaded.
- **Every block shows a preset**: a chain preset is also a preset of each block it switches on, under its own name
  (VoxStack's "Pop lead", AmpStack's genre presets), so after loading one every block's bar names it and the menu
  lists them under "VoxStack presets" / "AmpStack presets". The Diesl plugins offer their presets to the host
  (programs), so a DAW or script can pick one by name. New presets for the Nikous Mix template's settings (buses,
  drums, synths, returns with Return on, master, game): EQ, Comp, Saturation, Gate, Reverb, Delay, Doubler, Limiter.
- **Build in 8 minutes instead of 70** (#36, first step): link-time optimisation only for releases
  (`scripts/deploy.sh --release`, CMake `DIESL_LTO`); every plugin x format used to spend about 2 minutes in its LTO
  link. `scripts/deploy.sh voxstack diesleq ...` builds and installs only the plugins you name.
- **Compact knobs, big graphs** in every plugin: knobs about half the size, and the pictures share all the room
  between the header (or the block strip) and the knob row - the Compressor's graphs, the Reverb with its EQ curve
  a third of the picture, the EQ.
- **EQ like a FabFilter**: points on the curve to drag (Shift fine, double-click reset, wheel gain), right-click
  makes a band Dynamic - the point then pulses while it acts and the wheel sets its threshold (the row of Dyn
  buttons and sliders is gone). Diesl EQ opens at 1100 x 760.
- **Diesl Key** has a Song key: it follows the detection (Follow) or you pick it; the Nikous Key button hands it to
  ChordGun and the autotunes, so the Reaper panel is gone.
- **Diesl Chorus, Diesl Bitcrush, Diesl Tape** (#38): new plugins, not in the stacks. Juno-style chorus (Juno I, II,
  I+II...), bits and sample rate (12-bit sampler, 8-bit console, robot...), lo-fi tape with drive, wow, flutter,
  hiss and age (Studio reel, Worn cassette, VHS warble...). With tests.
- **One look for the block strips**: AmpStack and VoxStack draw their blocks with the same component (`BlockStrip`):
  tall tiles with the name, a live summary under it (Opto 3.0:1 -24 dB, 1/8 dotted, Ceiling -1.0 dB...) and the
  power button in the corner, in labelled groups (VoxStack: VOICE, EFFECTS, SPACE, OUT). Every Diesl plugin wears the
  same brand mark as AmpStack and VoxStack (the three bars, the first in the plugin's colour).
- **Diesl Limiter** (new plugin, the Limiter module): Safety mode as before, plus **Master** mode with a 2 ms
  lookahead (smooth, nothing over the ceiling, latency reported) and an **Input** knob for the loudness. Presets
  Master -1 dB and Master loud. Made for the master of the Nikous Mix template (the Finish script sets Input).
- **Return switch** on Diesl Reverb, Delay and Doubler: only the effect, no dry sound, for FX return tracks and ADT
  tracks. AmpStack and VoxStack leave it out.
- **Reverb picture**: the ducked tail is drawn (with the undocked one dashed and a bar for "singing"), and the band
  under it is now the reverb's EQ curve (Low cut, High cut and Tone), so you see where it rings.
- **Acoustic sim in AmpStack**: guitar body IRs (Dreadnought, Parlor) written into the library on start, played by
  the Cab with the amp off; presets Acoustic - Sim Dreadnought, Sim Parlor and Sim 12-string, level-matched to the
  others.
- **Low latency in every Diesl plugin that has latency**: Diesl Tune, Diesl Pitch and Diesl Saturation have the bolt
  in their header (saved with the project, the host is told at once): Tune about 3 ms instead of 18, Pitch 3.3 instead
  of 10.6, Saturation without oversampling and so without latency. Pitch's own switch on its page is gone. In
  VoxStack the header's bolt switches them all: Hard tune goes from 19 ms to about 3.3 ms. Playback in Reaper is
  compensated either way; the bolt matters when you sing or play live through the plugin.
- **Dynamic EQ**: the Low, Low mid, High mid and High bands can each be Static or **Dyn** (dynamic) with a Threshold.
  A dynamic band applies its gain only while that part of the sound is over the threshold (full gain 12 dB above), so
  it takes boom, mud, harshness or fizz out only when it is there. The curve moves live, the thin line shows the most
  it can do, and each band's row fills while it acts. Measured: a -9 dB dynamic band at 3 kHz leaves a quiet note
  untouched and takes a loud one exactly 9 dB down. New presets: Dynamic palm-mute boom, Dynamic harsh notes,
  Dynamic fizz control (Guitar), Vocal dynamic de-mud, Vocal dynamic de-harsh, Vocal proximity control (Vox). In
  AmpStack, VoxStack and Diesl EQ; off by default, so everything sounds as before.
- **Ducking reverb and delay**: new **Duck** and **Release** knobs on Reverb and Delay (AmpStack, VoxStack, Diesl
  Reverb / Delay). While you sing or play, the wet part dips by up to Duck dB and blooms back over Release in the
  gaps; the dry sound is not touched, a delay keeps feeding back. Measured: 12 dB of duck takes the tail exactly 12 dB
  down during a phrase and it is back within 1 dB 300 ms after. New presets Vocal plate ducked and Vocal throw ducked;
  VoxStack's Pop lead and Ballad duck their reverb (6 dB) and delay (8 dB). The Reverb picture shows the duck live.
  (Light EQ on the reverb was there already: Low cut, High cut and Tone.)
- Fix: the gate only approached silence when it closed (an exponential release), so a faint remainder came through
  and the EQ's spectrum zoomed in on it and drew it as a signal. The gate is exactly silent once it is 100 dB down,
  and the EQ picture no longer zooms into anything under -80 dB.

## 2026-11-24

- **VoxStack works like AmpStack now**: the same header - preset name with "*" when changed, arrows, Save, a preset
  menu by purpose (Lead, Backing, Effect, Dry, your own) with hints, the unsaved-changes question (Discard / Save /
  Save as / Cancel, with what changed per block), CPU / RAM / **LAT** with the latency of each block on hover, the
  **Low latency** bolt (Tune without its analysis wait, ~3 ms instead of 18, and Pitch's fast shifter), the
  **tuner** (button or T, mutes while open), IN / OUT with meters and the LIMIT pill, and the main menu (presets,
  settings, links, What's new, About). Tab moves to the next block. The preset's name is saved with the project.
  The OUTPUT tile is gone (its knobs are in the header).
- Tune: a **keyboard** (one octave) - click notes on or off, the Scale becomes Custom; the note you sing glows. **Auto
  key**: listens to the voice and sets Key and Scale (major or minor) once it is sure; the picture shows what it heard.
- **Diesl Key**: names the key of what plays through it (16k FFT chromagram, major / minor profiles, Memory 5-120 s;
  click the picture to listen again). Detected Key and Confidence are parameters too, for host scripts (the Nikous
  Key panel reads them).
- **Diesl Tuner**: AmpStack's tuner as a plugin for any track (A4 430-450 Hz, Mute). AmpStack's tuner and the plugin
  share one face now.
- Fix: factory block and chain presets in `Music/AmpStack/Presets/<Block>/Factory` were written once and never updated,
  so changes to shipped presets did not reach an existing library (VoxStack's Shout dry played without its new
  saturation). They are rewritten when they differ from the shipped ones now; your own presets (User) stay.
- **Diesl Saturation** and VoxStack's SATURATE block (after the EQ): Tape (soft, odd harmonics), Tube (warm, even
  harmonics, gritty when pushed) and Console (clean, then it bites); Drive, Tone, Mix and Output, twice oversampled.
  Drive keeps the level of quiet sound, so it changes the character, not the volume.
- VoxStack's **Limiter** is a block of its own now, the last one, after the Output level (Ceiling, new Release); the
  OUTPUT page is only Input and Output. Same parameters as before, so presets and projects keep their limiter.
- Compressor type **Peaks + leveler**: a FET at 4:1 takes the peaks 6 dB over the threshold, then the opto levels the
  rest (1176 into LA-2A). Rock lead, Punk shout and Shout dry use it; every VoxStack preset that colours the voice
  has its saturation in the plugin now (Punk shout and Shout dry: Tube 14 dB). Levels matched again.
- VoxStack: TUNE moves right after the gate (Gate, Tune, Comp, EQ, De-esser, ...): the autotune hears the voice clean,
  and compression, EQ and de-essing come after the correction, as on a studio vocal chain. Presets and projects
  are unchanged (the order is not stored). Tile names no longer get cut ("VOC...").
- **Diesl Tune** and VoxStack's TUNE block: pitch correction in the spirit of Graillon. Key, Scale (chromatic, major,
  minor, pentatonics, blues, harmonic minor, dorian), Speed (0 ms = the hard robotic snap, 20-60 ms natural, slow
  keeps vibrato) and Amount. A picture shows the sung pitch and where it is pulled to over the note lanes of the
  key. Measured: a note sung 40 cents sharp lands within 0.1 cent; a 5 Hz vibrato of +-30 cents is flattened to 2
  cents by the hard snap and kept (58 of 60) at Speed 300 ms. About 18 ms of latency, reported to the host.
- **Diesl Vocoder** and VoxStack's VOCODER block (#35): the voice's bands shape a carrier - Robot (a saw on the note
  you sing), Chord (a power chord on it), Whisper (noise) or a synth on the sidechain input (the plugin, channels 3/4
  in Reaper). Bands 12-32, Response, Formant, Octave, Sibilance (keeps the words clear) and Mix.
- VoxStack: TUNE after the de-esser, VOCODER after Pitch; new presets Hard tune, Robot vocoder, Daft chord vocoder,
  and five **dry** ones for templates whose sends bring the space (Lead, Whisper, Shout, Backing, Choir dry). Its
  chain presets are host presets now, so a host or a script can load one by name.

- **VoxStack** (#12): a new plugin, the vocal chain - Gate, Compressor, EQ, De-esser, Pitch, Doubler, Delay, Reverb,
  then Output with a safety limiter - built from the same modules as AmpStack, so every page is the Diesl plugin's.
  Nine chain presets levelled to the same loudness (Pop lead, Rock lead, Punk shout, Ballad, Rap and spoken, Backing
  vocals wide, Octave double, Telephone, Ambient wash), each block with its own presets too. VST3, LV2 and standalone
  (`voxstack`).
- **Diesl De-esser**: new module and plugin. Split-band, it turns only the S and T hiss down while it is too loud;
  Frequency, Threshold, Range, and Listen to hear what it takes away. Presets for low and high voices, bright mics.
- The chain itself is generic (`shared/chain/`), so the next one (a bus or drum chain) is a list of modules.

- **New plugins: Diesl Pitch, Diesl Doubler, Diesl Delay, Diesl Reverb** (#1). Every effect block is now a shared
  module: the same code is the block in AmpStack and a plugin of its own (VST3, LV2, standalone `diesl-pitch`,
  `diesl-doubler`, `diesl-delay`, `diesl-reverb`), each with the block's presets in Guitar and Vox. Diesl Delay syncs
  to the host tempo, Diesl Pitch reports its latency and has its own Low latency switch, Diesl Reverb plays the
  real spaces from `Music/AmpStack/Spaces` ("Get spaces" links the four OpenAIR downloads). Inside AmpStack nothing
  changes: same parameters, same sound (every existing test passes unchanged).
- Pitch has block presets now: Bass from guitar, Octave down blend, Drop D, Fifth harmony, Octave up, Whammy dive,
  Vocal octave below, Vocal fifth above.
- **Compressor characters** (#27): Type menu with Clean (as before), Opto, FET, Bus glue, Leveler + peaks (the
  two-compressor trick in one block) and Limiter; Mix for parallel compression; Ducking in the Diesl Comp from a
  sidechain input (channels 3/4 in Reaper). New pick-and-play presets: Opto smooth, FET punch, Vocal opto (LA-2A
  style), Vocal FET (1176 style), Vocal leveler + peaks, Bass opto, Bus glue gentle, Duck under the vocal, Drums
  parallel smash, Drums FET punch, Peak limiter. Older presets and projects load as Clean at 100 %.
- **Full-rig captures** (#18): a capture with the cabinet inside (NAM metadata, or a name like "full rig", "+ cab",
  "4x12") switches CAB off when you pick it, and an amp head after it switches CAB back on. The CAB tile says "In the
  amp capture", the Cab page explains it, the Amp page shows "Amp head" or "Full rig", the library has a FULL RIG
  badge and filter.
- New parameters are at the end of AmpStack's list again (Steep cuts had landed in the middle this morning).

- EQ: **Steep cuts** switch (#32). Low cut and High cut at 24 dB/oct instead of 12; on for new instances, off for
  presets and projects saved before (they sound as they did). The spectrum was right all along (measured against the
  filter on noise, within 0.1 dB); the 12 dB/oct cuts were just too gentle. The EQ curve uses the real sample rate.
- Pitch in **Low latency mode** uses a fast shifter (#28): single-period jumps, 2 ms crossfades, earlier jumps back
  on downshifts. Pick attacks come out after 3.3 ms instead of 10.6 (reported to the host), and on the guitar DI the
  delay while playing at -12 drops from about 23 to 12 ms on average, for a bit more wobble. Normal mode unchanged.
  A/B renders of both from your DI: `~/Music/Reaper/AB - pitch latency (#28)` (D = normal, E = fast).
- Low latency mode has its own button in the header, a bolt next to the tuner, lit while on (#31).
- General presets (Special) are chain-only now (#22): they change gate, comp, pitch, EQ, doubler, delay and reverb and
  keep the amp, pedal, cab and levels. Before, they turned the cab off and played the amp head without a cabinet (or
  a bare DI). Older copies in the library are replaced automatically.
- Pair presets match L and R in the lows (Pop Punk and Alternative R lose some low end, Pop Punk L gains some).
- All factory presets re-levelled to -18 dB (+-0.05). The level test now waits for the cab IR to swap in; before, it
  measured some presets without the cab, so the earlier pass was off by up to 2 dB. "Bass - From Guitar" was 9 dB
  too quiet since the Pitch rework.
- Reverb block presets for Real space (#7): Real room, Real chamber, Real hall, Cathedral and Vocal real hall load
  their OpenAIR space. Block presets can carry a file now: saving a reverb preset keeps the space that plays.
- New genre presets on real spaces: "Ambient - Cathedral Clean" (York Minster) and "Indie - Stairwell Jangle".
- Cab page: **Mic** (centre to edge), **Distance** (close to backed off) and **Resonance** (the 110 Hz bump) (#29).
  Filters after the IR, no second convolution, nothing runs at the neutral settings; the curve shows the IR as
  measured (thin) and what you hear.
- Library tabs in signal order: AMPS, CABS, PEDALS (#30).

## 2026-11-16

- Pitch is one mode now (#17): **Interval** -12..+12 semitones, **Dry / Wet**, **Tone** (new, darkens only the
  shifted sound, 400-800 Hz turns an octave down into a round bass) and **Glide**. The Sub, Octaver, Shift and Bass
  buttons are gone, and with them the band shifter, the clean sub and the bass voice. The shifter is the splice
  shifter with longer jumps (at least 13 ms, crossfaded over half the jump), chosen by A/B renders of a guitar DI
  against Signalsmith Stretch: half the pitch wobble of the previous Shift on mid and high notes, same CPU (0.2 %).
- Pitch reports its latency to the host: 10.6 ms, and a pick attack comes out exactly then at every interval (an
  upshift no longer plays a double attack); the dry part of Dry / Wet is delayed to match.
- Old presets and projects load onto the new controls: Octaver -> the louder octave with its level against Dry as
  Dry / Wet, Sub -> -12 with Tone 400 Hz, Bass (and the old Bass Sim) -> -12 with the bass level against the guitar
  level as Dry / Wet and the bass tone as Tone, Shift unchanged (whole semitones). The old parameters stay, unused.
  Shipped presets and the built-in "General - Guitar + Bass", "Octave Down Fuzz" and "Drop D Shift" use the new
  controls; "Bass - From Guitar" is Pitch -12 at 100 % with Tone 500 Hz. Bass Drive has no counterpart.
- New render tool for the pitch A/B: `AMPSTACK_PITCH_RENDER=<folder> AmpStackTests "pitch render"` writes WAVs and
  prints the measurements (Signalsmith Stretch and Linear are test-only submodules for it).
- Block presets grouped by what they are for: the menu shows **Guitar** and **Vox** sections (Bus, Drums and
  Instruments can follow), each factory preset with a few words on what it suits next to its name and in the
  tooltip. New Vox presets: EQ (Vocal clarity, Vocal de-mud, Vocal air, Backing vocals thin), Comp (Vocal
  leveler, Vocal upfront, Vocal gentle), Gate (Vocal breaths down), Delay (Vocal slap, Vocal throw quarter),
  Reverb (Vocal plate, Vocal room), Doubler (Vocal double). Your own presets stay under "Your presets".
- Reverb: a Real space mode next to the algorithmic one (switch on the Reverb page; new Reverb Mode parameter,
  appended, default Algorithmic, so every existing preset and project sounds exactly as before, tested
  bit-identical). Real space convolves with a measured impulse response: Size stretches it (0.6x to 1.6x, 50 % =
  as measured), Decay shortens it with an exponential fade (above the space's own decay it plays as measured),
  Tone darkens the tail and keeps the first reflections bright, pre-delay, low / high cut and Mix work as before.
  The picture draws the IR's real envelope and decay time. Zero latency; a 6 s space (the cap) costs about 2 % of
  one core at 128-sample blocks. Reading and reshaping the IR run on the loader thread, the convolution swaps it in
  with a crossfade.
- Sound kit: four optional OpenAIR spaces (University of York, CC BY 4.0) with their credits: Terry's Typing Room
  (small room), the Stairway at the University of York (chamber), Spokane Woman's Club (hall) and York Minster (big
  ambient). Download .wav links go to the York file server (openairlib.net itself is offline); the files go into
  Music/AmpStack/Spaces/<name>. The optional rows do not count towards the kit being complete or the header's
  SOUND KIT x/7. The Reverb page lists every IR in the Spaces folder, names the chosen space with its authors and
  licence, and links to the Sound kit while the folder is empty. Presets store the space as "@Spaces/<folder>|<file>",
  so a space downloaded later is picked up; a missing one is reported and its reference survives saving.

- Library: a capture pack is one row now ("Vox AC30S1 - 10 steps"), by the same rule as Gain steps (one folder,
  captures with an order in the name); folders without an order stay file by file. Picking the row loads the
  step you played last in that pack (else the first), Gain on the Amp page switches between them, and the row
  stays lit and says which step plays. Search finds a pack by any step's name, Recent shows it once, its star
  marks the step that plays, and the arrows (in the library and on the Amp page) skip over it as one entry.
- Amp page: the Gain knob is always there. Without a pack it is grey, with a tooltip saying why ("This capture
  has no gain steps; packs with numbered files get them"), and Input is just "Input". With a pack, the playing
  step's name sits under the knob ("Hair Clip", cut short with "..." when long; the full file name on hover).
- Amp page: a capture info box under the file: the step in its pack (with a row of dots), the rate it was
  trained at (and whether it is resampled), its stored loudness and what Normalise does with it, its input
  calibration (0 dBFS = x dBu) and a meter of the level going into the capture, after Input.
- Cab page: the IR's frequency response curve (20 Hz - 20 kHz, smoothed over a sixth of an octave, 0 dB = its
  loudest point) with its length, sample rate and channels. Measured on the loader thread when the IR loads.
- Pitch > Shift is a whammy now, and clean: a new shifter (a delay line read at the pitch ratio that jumps by
  whole periods of the note, found by correlation, with a 4 ms crossfade) replaces the band shifter in Shift mode.
  Measured on a held note with harmonics: the junk next to the shifted harmonics drops from about -5 dB to -31 dB
  or lower, the level holds within 0.03 dB (no warble), tuning within 0.1 cent, a pick attack comes through in
  5-9 ms and rises as sharply as played (the band shifter took about 50 ms), CPU about 0.2-0.6 % of one core
  (about half the old one). Chords keep every note steady; at big intervals they get a slight chorus, like the
  hardware. Latency 3-12 ms depending on the note (low E about 10 ms), shown under LAT, not reported to the host.
- Shift has new Steps (whole semitones, on by default) and Glide (0-1000 ms, 60 ms) controls: Steps off moves
  freely for bends and dives, Glide sets how long a move between two positions takes. Old presets load with Steps
  on and play the same intervals.
- Amp: Gain steps through a capture pack. When the loaded capture sits in a folder of captures whose names
  carry an order (a leading number like the Vox AC30 10-pack's "01. Pedal Clean - Gain 1 ...", or "Gain N"),
  the Amp page shows a Gain knob (1 / 10 ... 10 / 10) and Input becomes the fine trim on top. Each step
  crossfades over 40 ms (no click, tested), only then do two captures run at once, and the steps next to the
  current one are loaded ahead. The capture strip shows the place in the pack ("Gain 4 / 10 Hair Clip").
  The step is automatable (Amp Gain Step, appended); presets and projects store the file that plays and the
  step follows it, a preset that names the pack by reference keeps doing so. Folders without an order (the
  EVH 5150 III flavours) show no Gain knob.
- Builds for Windows and macOS: a GitHub Actions workflow builds all four plugins on Linux, Windows (MSVC) and
  macOS (universal arm64 + x86_64) as VST3, LV2, standalone and AU (macOS), runs the tests and pluginval, and
  uploads a zip per OS. Run it by hand or push a `v*` tag (that also drafts a release); see docs/developing.md > Builds.
- The CMake build is portable now: AU only on macOS, MSVC gets `/utf-8 /bigobj`, macOS targets 11.0, and the
  changelog for "What's new" is compiled in as bytes (MSVC refuses string literals over 16 KB).
- Latency in the header (LAT x ms, third line under CPU / RAM); hovering it lists what it is made of: a
  resampled capture, Pitch Shift's settle time, the host buffer. Low latency mode (menu > Settings, global, not in
  presets) runs captures at the host rate without the resampler: 0 ms from AmpStack, the tone shifts a little
  when the host rate differs from the capture's. The resampler only adds about 0.6 ms, the host buffer is by far
  the biggest part.
- Bass Sim is now a mode of Pitch (Sub / Octaver / Shift / Bass): one tile less in the chain. Bass mode has the
  same controls (follow chords switch, bass level, tone, drive, guitar level). Old presets and projects with the
  Bass Sim on move over by themselves when they load and sound the same.
- Sound kit: drag a downloaded zip or .nam / .wav files onto the window. Onto a row they go into that item's
  folder, anywhere else into the folder their name points to (the AC30 pack's captures do not name the amp, so
  those go onto their row). A wrong kind (an IR on an amp row) is refused with a message. The next missing item
  is outlined and named in the instructions.
- Unsaved changes: switching presets (arrows, menu) with edits now asks in a panel inside the plugin window
  that says what changed ("4 changes: EQ (2), Amp, Levels") with Discard (red), Save (green, own presets),
  Save as new / Save as my preset, Cancel. Enter saves, Esc or a click outside cancels. Host program changes
  still switch right away (the host decides), the question can be turned off in Settings as before.
- EQ picture shows what the EQ does: the gap between the before (blue) and after (green) spectrum is filled red
  where the EQ removes and green where it adds, the spectrum scale follows the input level (60 dB range, so a
  12 dB cut is clearly visible), the curve has 0 dB / -12 labels and a legend. With Delta on, the after spectrum
  turns orange and shows exactly what you hear. Same in Diesl EQ.
- Presets per block: Gate, Comp, EQ, Doubler, Delay and Reverb have a preset strip in their page header
  (previous / next, menu, save). Loading one changes only that block, the rest of the chain stays. The name shows
  which preset the block matches, with `*` after an edit. Factory starting points: EQ (Flat, Tighten low end,
  Cut mud 300 Hz, Presence for the mix, Scoop, Dark and warm, Tame high-gain fizz, Telephone), Comp (Gentle
  leveling, Country squash, Sustain for leads, Funk clean), Gate (Light, Tight, Swell), Delay (Slapback, Dotted
  eighth, Quarter ping-pong, Ambient trail), Reverb (Small room, Plate, Hall, Ambient wash), Doubler (Tight,
  Loose, Subtle widen). Files live in `Presets/<Block>/Factory` and `User`; Diesl Gate / Comp / EQ show the same
  strip and read the same files, so a preset saved in one appears in the other.
- Gate, compressor and EQ are now modules shared by AmpStack and three new plugins of their own:
  **Diesl Gate**, **Diesl Comp** and **Diesl EQ** (VST3, LV2, standalone). Same knobs, graphs and help as
  the blocks in AmpStack, with a small header (on/off, in / out meters). Stereo-linked gate and compressor,
  EQ on both channels. AmpStack sounds and looks the same; presets and projects keep working.

- Doubler page: the stage from above (you in the middle, the doubles left / right by Width and Double) and
  live lanes showing how late each double plays, with a trail for the Humanize drift.
- Reverb page: a picture of one pluck through the reverb (pre-delay, early reflections by Size, tail over
  Decay, brightness) and the band it keeps; new Low cut / High cut on the reverb tail.
- EQ spectrum fixed: a high cut now shows (Blackman-Harris window, averaged bins; tested).
- The hidden library no longer pops open when picking Amp / Pedal / Cab; Browse opens it on purpose.
- Prev / next arrows step through the library list as shown (search, filter, folder).
- Library: folder filter (one pack at a time).
- Clean presets run on the AC30 pack's Pedal Clean / Historic Chime through the Bassman 2x12; the Fender
  Twin capture (broke up too early) left the sound kit, which now has 7 items.
- EQ: the spectrum shows before the EQ in blue and after it in green, with a Both / Before EQ / After EQ
  switch; the Bypass EQ button is gone (the block's power button does that).
- Sound kit: Check per item (captures must load, IRs must read, every preset must find its exact file),
  Recheck all, a red "SOUND KIT x/8" button in the header whenever something is missing.
- Orange Rockerverb 50 added to the kit; new Pop Punk - Orange Crunch / Orange Wall, Pair - Pop Punk R uses it.
- Clean presets were driven too hard (compressor makeup into a Twin captured at volume 4): amp input down 10 dB.
- Presets level-matched on the real downloaded kit in two passes (limiter-aware); extra gain spills onto the
  amp output when the output knob runs out.
- EQ: live before/after spectrum under the curve, Delta (hear only what the EQ changes), Bypass EQ.
- Tuner and Save are icons; the header shows CPU and RAM of this instance on two lines, with hover help.
- Verified the cabinet convolution against the IR files (exact match); tests can run against the real kit
  with AMPSTACK_KIT_FROM=<library>.
- Sound kit: the factory presets are now amp-head captures (no cabinet inside) plus separate cabinet IRs, all
  free on TONE3000: Fender Twin '75, Vox AC30S1 pack, Marshall JCM800 2203, EVH 5150 III pack; Fender Bassman
  2x12, Marshall 4x12 Greenback and Mesa 4x12 V30 cabinets. Menu > Sound kit lists them with a tick per item,
  opens the download page and the folder they belong in, unpacks zips and turns green by itself; it opens at
  start while something is missing.
- Presets point at library files by reference ("@Amps/Vox AC30|historic chime") instead of absolute paths,
  so they work on any machine; projects keep the reference, so a kit downloaded later is picked up.
- A test checks that every factory preset points into the sound kit, and where the kit is downloaded, that
  each reference hits a concrete file (a specific IR, not a fallback).
- New factory presets Acoustic - Natural, Bass - DI and Bass - From Guitar; the Nikous user presets are gone.
- Delay defaults to tempo sync, 1/4 dotted (new division). A new instance shows "- no preset -" in the host.
- Gate and Compressor pages show a live graph like a studio compressor: the last seconds of input, output
  and gain reduction scrolling by with the threshold, plus the transfer curve with a dot where you are now.
- Gate has an Attack knob (fast keeps the pick, slow swells in).
- Safety limiter at the very end, on by default (-1 dB ceiling): the LIMIT pill next to OUT switches it and
  lights up while it catches peaks.
- Reverb has separate Size (how big the space is) and Decay (how long it rings).
- Presets in folders: one per genre (Pop Punk, Blues, Metal, ...) and Special for pairs and general chains;
  the "-ish" style presets moved to their genres. The preset menu follows the folders. The plugin's own
  general presets are now "General - ..." in Special.
- Hover help waits on every element again instead of popping up everywhere once one tip was shown.
- The tab that brings the hidden library back sits further in, centred on the panel.
- An empty library tab links to TONE3000 to get more captures and IRs.
- Presets are level-matched on a realistic guitar take (plucked chords and riffs at -20 dB RMS) instead of a
  sine: high-gain presets were too loud and close to clipping, cleans too quiet. All presets now land at the
  same loudness with headroom.
- New knobs: machined 3D body with a drop shadow, glowing value arc and a glowing LED pointer.
- Menu is a hamburger icon at the top right, with links (TONE3000 for more captures, library folder, GitHub).
- Hidden library leaves no gutter: a small round tab on the panel edge brings it back, a chevron in the
  library's tab row hides it.
- Hover help everywhere: every knob, mode, chain block and library control explains in plain words what it
  does and when to touch it.
- In Reaper the plugin shows as plain "AmpStack" and the Nikous presets lost their bracketed descriptions.
- AmpStack 0.2.0.
- Fix: the VST3 / LV2 builds could not load any capture ("no config parser registered for architecture").
  NAM's architectures register from static initialisers that the linker dropped; the NAM objects now go
  straight into every plugin binary. A new test loads the built VST3 like a host and checks a capture plays.
- Library folder `Music/AmpStack` with `Amps/`, `Pedals/`, `Cabs/` and `Presets/`, the same on Linux, macOS
  and Windows; created on first run and always watched. Settings in the system's per-user config folder.
  Presets move over from the old `~/.local/share` location once. Build flags work with MSVC and Apple Silicon.
- Presets split into Factory (never overwritten) and User; the preset menu groups factory presets by style.
  New "Nikous" presets for the Nikous Mix template (rhythm L/R, lead, high gain, acoustic, bass).
- Pitch: new clean "Sub" mode (monophonic, phase-locked sine an octave down) next to Octaver and Shift.
  Bass Sim: Clean (single notes) or Chords (lo-fi) mode.
- Chain grouped into PRE / RIG / POST / BASS; the library panel can be hidden (L).
- Menu with presets, settings, version and a "What's new" window built from this changelog.
- Switches (normalise, delay sync, ping-pong, tuner mute) show a clear green ON / red OFF.
- Tuner: green when in tune, red when not, with a glow; median + glide smoothing keeps the needle calm.
## 2026-11-15

- New repo for own audio tools (plugins, Reaper scripts, docs).
- AmpStack 0.1.0: native Linux guitar plugin (VST3, LV2, standalone).
  - Chain: noise gate, compressor, pitch (octaver / shift), NAM amp (A1 + A2 captures, resampling,
    loudness normalisation), cabinet IR, 6-band EQ with curve, stereo doubler, bass simulator.
  - Own polyphonic low-latency pitch shifter: in tune to < 0.5 cent, ~8 ms onset, works on chords.
  - Library browser with search, favourites, recent and audition on arrow keys; prev/next on amp and cab.
  - XML presets with six factory chains and an edited marker.
  - 23 tests (DSP, NAM, processor, presets, library, editor), pluginval strictness 8 passes.
  - CPU: ~2.3 % of one core for gate + amp + EQ, ~5.2 % with every block on.
- AmpStack: Pedal block (a second NAM slot for drive / fuzz / boost captures, own PEDALS library tab),
  stereo Delay (tempo sync with dotted and triplet divisions, ping-pong, darker repeats) and an FDN Reverb.
  Delay + reverb cost ~0.4 % of one core. Older presets now reset unknown parameters to defaults.
- AmpStack: tuner (YIN, < 0.5 cent, button or T key) that mutes the output while open.
- 24 presets with amp models from `~/Music/Amp Models` (now `~/Music/AmpStack/Amps`): genre presets (pop punk, alternative, blues, crunch,
  brit pop, indie, lead), "-ish" style presets (Gojira, Mayer, Blink) and five L/R pairs for real double
  tracking. All level-matched; generated by `scripts/make-genre-presets.py`, copies in `plugins/ampstack/presets`.
