# Agent notes for diesl-audio

- Solo repo: commit straight to `main`. English in code, docs and commits.
- Keep `CHANGELOG.md` (date sections, newest first) up to date at the end of every session.
- Build + test + install: `scripts/deploy.sh` (about 8 min, all plugins), `scripts/deploy.sh voxstack diesleq` for only
  some, `--release` with LTO (slow, ~70 min). Tests must pass before installing; add a test with every DSP change.
- Real-time rules for `processBlock`: no allocation, no locks other than `ScopedTryLock`, no file access.
  Loading (models, IRs) happens on the loader thread or JUCE's convolution thread.
- Third-party code lives in `external/` as submodules; do not edit it, wrap it.
- Check UI changes with `AMPSTACK_SCREENSHOT=docs/screenshots` and look at the PNGs.
