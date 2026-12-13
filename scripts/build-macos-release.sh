#!/usr/bin/env bash
# Builds the macOS release: all plugins (VST3, AU, the stacks' standalone apps) for Apple Silicon only, the tests, an
# ad-hoc signature on every bundle, one zip per plugin in dist/macos. The macOS twin of scripts/build-linux-release.sh.
# Made for the GitHub runner (.github/workflows/macos-release.yml, there is no Mac at home); works on any Mac with
# Xcode command line tools, CMake, Ninja and Python 3.
#
#   scripts/build-macos-release.sh [version]      (default: YYYY-MM-DD-<commit>; JOBS=n for the compile jobs)
#
# Not signed by Apple (no Developer ID, no notarisation): the ad-hoc signature is what Apple Silicon needs to run the
# code at all, and packaging/macos/install.sh lifts the download quarantine. arm64 only: a universal build doubles the
# size, and the download page takes 25 MiB per file.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."

[[ -z "$(git status --porcelain --untracked-files=no)" ]] || { echo "commit first: the version names the commit" >&2; exit 1; }
[[ -f external/juce/CMakeLists.txt ]] || git submodule update --init --recursive
version="${1:-$(date +%F)-$(git rev-parse --short=7 HEAD)}"
jobs="${JOBS:-$(sysctl -n hw.ncpu)}"
build=build-macos-release
started=$SECONDS

echo "== Diesl Audio $version for macOS ($jobs jobs)"
# -dead_strip drops unreferenced code; the download page takes 25 MiB for the whole set.
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_MODULE_LINKER_FLAGS=-Wl,-dead_strip -DCMAKE_SHARED_LINKER_FLAGS=-Wl,-dead_strip -DCMAKE_EXE_LINKER_FLAGS=-Wl,-dead_strip \
  ${CMAKE_EXTRA:-}
cmake --build "$build" --parallel "$jobs"

# Local symbols out (about a third of each binary, like the strip on Linux), then an ad-hoc signature over each whole
# bundle (the linker signs only the binary inside). Stripping breaks a signature, so it comes first.
while IFS= read -r -d '' bundle; do
  find "$bundle/Contents/MacOS" -type f -perm -u+x -exec strip -x {} +
  codesign --force --deep --sign - "$bundle"
done < <(find "$build/plugins" -path '*_artefacts/Release/*' \( -name '*.vst3' -o -name '*.component' -o -name '*.app' \) -prune -print0)

export CI=1   # the CPU budgets of the speed tests get CI's headroom
export AMPSTACK_HOME="${TMPDIR:-/tmp}/diesl-release-tests"
"$build/plugins/ampstack/AmpStackTests_artefacts/Release/AmpStackTests"

rm -rf dist/macos
python3 scripts/package-plugins.py "$build" dist/macos macos "$version"
echo "== dist/macos ready in $(( (SECONDS - started) / 60 )) min"
