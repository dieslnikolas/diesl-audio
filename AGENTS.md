# Agent notes for diesl-audio

- Solo repo: commit straight to `main`. English in code, docs and commits.
- Keep `CHANGELOG.md` (date sections, newest first) up to date at the end of every session.
- Build + test + install (#36), which command when:
  - day to day: `scripts/deploy.sh voxstack diesleq` - only the plugins you touched (plus the tests). After a change in
    one module's `.cpp` that is seconds, after a core header (`EffectModule.h`, `LookAndFeel.h`) under a minute.
  - after a change that reaches every plugin, or a fresh clone: `scripts/deploy.sh` (all plugins; a clean build of the
    20 Diesl plugins alone is about 6 min on 16 cores). ccache is used when it is installed.
  - release: `scripts/deploy.sh --release` with LTO (slow: about 2 min per plugin link).
  Tests must pass before installing; add a test with every DSP change.
- The module plugins share one compiled copy of `shared/` (`diesl_module_code` in `shared/DieslShared.cmake`). Shared
  code must not use `JucePlugin_*` macros; the stacks and the tests still compile `shared/` themselves.
- Real-time rules for `processBlock`: no allocation, no locks other than `ScopedTryLock`, no file access.
  Loading (models, IRs) happens on the loader thread or JUCE's convolution thread.
- Third-party code lives in `external/` as submodules; do not edit it, wrap it.
- Check UI changes with `AMPSTACK_SCREENSHOT=docs/screenshots` and look at the PNGs.
