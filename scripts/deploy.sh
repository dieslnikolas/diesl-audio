#!/usr/bin/env bash
# Build the plugins in Release, run the tests and install them for the current user:
#   VST3 -> ~/.vst3, LV2 -> ~/.lv2, standalone apps -> ~/.local/bin
# Re-running replaces the previous build. Reaper picks new plugins up on its next start
# (or Options > Preferences > Plug-ins > VST > Re-scan).
#
# Usage: scripts/deploy.sh [--skip-tests] [--check]
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="$root/build"
artefacts="$build/plugins/ampstack/AmpStack_artefacts/Release"

if [[ "${1:-}" == "--check" ]]; then
    for p in "$HOME/.vst3/AmpStack.vst3" "$HOME/.lv2/AmpStack.lv2" "$HOME/.local/bin/ampstack"; do
        if [[ -e "$p" ]]; then echo "installed  $p ($(date -r "$p" '+%F %T'))"; else echo "missing    $p"; fi
    done
    exit 0
fi

cmake -S "$root" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release > /dev/null
cmake --build "$build" --target AmpStack_VST3 AmpStack_LV2 AmpStack_Standalone AmpStackTests

if [[ "${1:-}" != "--skip-tests" ]]; then
    "$build/plugins/ampstack/AmpStackTests_artefacts/Release/AmpStackTests" | tail -1
fi

mkdir -p "$HOME/.vst3" "$HOME/.lv2" "$HOME/.local/bin"
rsync -a --delete "$artefacts/VST3/AmpStack.vst3/" "$HOME/.vst3/AmpStack.vst3/"
rsync -a --delete "$artefacts/LV2/AmpStack.lv2/" "$HOME/.lv2/AmpStack.lv2/"
install -m 755 "$artefacts/Standalone/AmpStack" "$HOME/.local/bin/ampstack"

echo "Installed AmpStack: ~/.vst3/AmpStack.vst3, ~/.lv2/AmpStack.lv2, ~/.local/bin/ampstack"
