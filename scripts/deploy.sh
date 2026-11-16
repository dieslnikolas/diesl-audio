#!/usr/bin/env bash
# Build the plugins in Release, run the tests and install them for the current user:
#   VST3 -> ~/.vst3, LV2 -> ~/.lv2, standalone apps -> ~/.local/bin
# Plugins: AmpStack and the shared modules as plugins of their own (Diesl Gate, Diesl Comp, Diesl EQ).
# Re-running replaces the previous build. Reaper picks new plugins up on its next start
# (or Options > Preferences > Plug-ins > VST > Re-scan).
#
# Usage: scripts/deploy.sh [--skip-tests] [--check]
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="$root/build"

# target | product name | artefacts folder | standalone command
plugins=(
    "AmpStack|AmpStack|plugins/ampstack/AmpStack_artefacts/Release|ampstack"
    "DieslGate|Diesl Gate|plugins/modules/DieslGate_artefacts/Release|diesl-gate"
    "DieslComp|Diesl Comp|plugins/modules/DieslComp_artefacts/Release|diesl-comp"
    "DieslEQ|Diesl EQ|plugins/modules/DieslEQ_artefacts/Release|diesl-eq"
)

if [[ "${1:-}" == "--check" ]]; then
    for entry in "${plugins[@]}"; do
        IFS='|' read -r target name dir cmd <<< "$entry"
        for p in "$HOME/.vst3/$name.vst3" "$HOME/.lv2/$name.lv2" "$HOME/.local/bin/$cmd"; do
            if [[ -e "$p" ]]; then echo "installed  $p ($(date -r "$p" '+%F %T'))"; else echo "missing    $p"; fi
        done
    done
    exit 0
fi

targets=(AmpStackTests)
for entry in "${plugins[@]}"; do
    IFS='|' read -r target name dir cmd <<< "$entry"
    targets+=("${target}_VST3" "${target}_LV2" "${target}_Standalone")
done

cmake -S "$root" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release > /dev/null
cmake --build "$build" --target "${targets[@]}"

if [[ "${1:-}" != "--skip-tests" ]]; then
    "$build/plugins/ampstack/AmpStackTests_artefacts/Release/AmpStackTests" | tail -1
fi

mkdir -p "$HOME/.vst3" "$HOME/.lv2" "$HOME/.local/bin"
for entry in "${plugins[@]}"; do
    IFS='|' read -r target name dir cmd <<< "$entry"
    artefacts="$build/$dir"
    rsync -a --delete "$artefacts/VST3/$name.vst3/" "$HOME/.vst3/$name.vst3/"
    rsync -a --delete "$artefacts/LV2/$name.lv2/" "$HOME/.lv2/$name.lv2/"
    install -m 755 "$artefacts/Standalone/$name" "$HOME/.local/bin/$cmd"
    echo "Installed $name: ~/.vst3/$name.vst3, ~/.lv2/$name.lv2, ~/.local/bin/$cmd"
done
