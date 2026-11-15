# Changelog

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
