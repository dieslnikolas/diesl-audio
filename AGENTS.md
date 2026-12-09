# Agent notes for diesl-audio

- Solo repo: commit straight to `main`. English in code, docs and commits.
- Keep `CHANGELOG.md` (date sections, newest first) up to date at the end of every session.
- Build + test + install (#36), which command when:
  - day to day: `scripts/deploy.sh voxstack diesleq` - only the plugins you touched (plus the tests). After a change in
    one module's `.cpp` that is seconds, after a core header (`EffectModule.h`, `LookAndFeel.h`) under a minute.
  - after a change that reaches every plugin, or a fresh clone: `scripts/deploy.sh` (all plugins; a clean build of the
    20 Diesl plugins alone is about 6 min on 16 cores). ccache is used when it is installed.
  - release: `scripts/deploy.sh --release` with LTO. Measured 2026-12-02 on 16 cores, GCC 16, no ccache, all 28
    targets: clean build 6 min 40 s with LTO vs 8 min 20 s without (LTO skips codegen for unused code), but a rebuild
    after one shared `.cpp` takes 2 min 46 s vs 4 s, because every plugin link (~100-145 s each) redoes codegen.
    `--release` and day-to-day share `build/`, so switching between them recompiles everything.
  - CI (`.github/workflows/build.yml`) is disabled since 2026-12-09 (private repo, paid minutes); releases are built
    locally (docs/release.md). When enabled it builds without LTO: its links cannot come from ccache, the 2-3 core runners
    would spend ~45 CPU-min on Linux links alone (more for the macOS universal build at 10x minutes), and the DSP
    gain is unmeasured.
  Tests must pass before installing; add a test with every DSP change.
- The module plugins share one compiled copy of `shared/` (`diesl_module_code` in `shared/DieslShared.cmake`). Shared
  code must not use `JucePlugin_*` macros; the stacks and the tests still compile `shared/` themselves.
- Real-time rules for `processBlock`: no allocation, no locks other than `ScopedTryLock`, no file access.
  Loading (models, IRs) happens on the loader thread or JUCE's convolution thread.
- Third-party code lives in `external/` as submodules; do not edit it, wrap it.
- Never open windows on the owner's desktop (they steal focus while he types): pluginval with `--skip-gui-tests` or
  through `scripts/headless.sh` (an invisible KWin display that ends with the command), no `DISPLAY=:0`, no Reaper or
  standalone launches, Chrome only headless. Announce builds before running them.
- UI follows `docs/UI.md` (one header / menu / footer frame for every plugin, sections without empty space). Check UI
  changes with `AMPSTACK_SCREENSHOT=docs/screenshots` and look at the PNGs.
