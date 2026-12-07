#!/usr/bin/env bash
# Build the plugins in Release, run the tests and install them for the current user:
#   VST3 -> ~/.vst3; AmpStack, VoxStack and BassStack also as standalone apps -> ~/.local/bin (the Diesl plugins are VST3 only)
# Plugins: AmpStack, VoxStack, BassStack and the shared modules as plugins of their own (Diesl Gate, Comp, EQ, Limiter, Doubler,
# Delay, Reverb, Pitch, De-esser, Tune, Vocoder, Saturation, Tuner, Key), and the Diesl Synth and Diesl Drums instruments.
# Re-running replaces the previous build. Reaper picks new plugins up on its next start
# (or Options > Preferences > Plug-ins > VST > Re-scan).
#
# Usage: scripts/deploy.sh [--skip-tests] [--check] [--release] [plugin ...]
#   plugin ...   only these (target or name, any case: voxstack, DieslEQ, "diesl eq"); default all. The tests
#                always build and run unless --skip-tests.
#   --release    with link-time optimisation (slow: about 2 min per plugin and format, #36); day-to-day without.
set -euo pipefail

skip_tests=0 check=0 lto=OFF
only=()
for arg in "$@"; do
    case "$arg" in
        --skip-tests) skip_tests=1 ;;
        --check) check=1 ;;
        --release) lto=ON ;;
        *) only+=("$(echo "$arg" | tr '[:upper:]' '[:lower:]' | tr -d ' ')") ;;
    esac
done

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="$root/build"

# target | product name | artefacts folder | standalone command
plugins=(
    "AmpStack|AmpStack|plugins/ampstack/AmpStack_artefacts/Release|ampstack"
    "VoxStack|VoxStack|plugins/voxstack/VoxStack_artefacts/Release|voxstack"
    "BassStack|BassStack|plugins/bassstack/BassStack_artefacts/Release|bassstack"
    "DieslGate|Diesl Gate|plugins/modules/DieslGate_artefacts/Release|"
    "DieslComp|Diesl Comp|plugins/modules/DieslComp_artefacts/Release|"
    "DieslEQ|Diesl EQ|plugins/modules/DieslEQ_artefacts/Release|"
    "DieslDoubler|Diesl Doubler|plugins/modules/DieslDoubler_artefacts/Release|"
    "DieslDelay|Diesl Delay|plugins/modules/DieslDelay_artefacts/Release|"
    "DieslReverb|Diesl Reverb|plugins/modules/DieslReverb_artefacts/Release|"
    "DieslPitch|Diesl Pitch|plugins/modules/DieslPitch_artefacts/Release|"
    "DieslDeesser|Diesl De-esser|plugins/modules/DieslDeesser_artefacts/Release|"
    "DieslTune|Diesl Tune|plugins/modules/DieslTune_artefacts/Release|"
    "DieslVocoder|Diesl Vocoder|plugins/modules/DieslVocoder_artefacts/Release|"
    "DieslSaturation|Diesl Saturation|plugins/modules/DieslSaturation_artefacts/Release|"
    "DieslTuner|Diesl Tuner|plugins/modules/DieslTuner_artefacts/Release|"
    "DieslKey|Diesl Key|plugins/modules/DieslKey_artefacts/Release|"
    "DieslLimiter|Diesl Limiter|plugins/modules/DieslLimiter_artefacts/Release|"
    "DieslChorus|Diesl Chorus|plugins/modules/DieslChorus_artefacts/Release|"
    "DieslBitcrush|Diesl Bitcrush|plugins/modules/DieslBitcrush_artefacts/Release|"
    "DieslTape|Diesl Tape|plugins/modules/DieslTape_artefacts/Release|"
    "DieslMix|Diesl Mix|plugins/modules/DieslMix_artefacts/Release|"
    "DieslSpace|Diesl Space|plugins/modules/DieslSpace_artefacts/Release|"
    "DieslDrumBus|Diesl Drum Bus|plugins/modules/DieslDrumBus_artefacts/Release|"
    "DieslSynth|Diesl Synth|plugins/modules/DieslSynth_artefacts/Release|"
    "DieslDrums|Diesl Drums|plugins/modules/DieslDrums_artefacts/Release|"
)

# Keep only the plugins named on the command line.
if (( ${#only[@]} )); then
    picked=()
    for entry in "${plugins[@]}"; do
        IFS='|' read -r target name dir cmd <<< "$entry"
        t="$(echo "$target" | tr '[:upper:]' '[:lower:]')"; n="$(echo "$name" | tr '[:upper:]' '[:lower:]' | tr -d ' ')"
        for o in "${only[@]}"; do [[ "$o" == "$t" || "$o" == "$n" ]] && picked+=("$entry"); done
    done
    (( ${#picked[@]} )) || { echo "no such plugin: ${only[*]}" >&2; exit 1; }
    plugins=("${picked[@]}")
fi

if (( check )); then
    for entry in "${plugins[@]}"; do
        IFS='|' read -r target name dir cmd <<< "$entry"
        for p in "$HOME/.vst3/$name.vst3" ${cmd:+"$HOME/.local/bin/$cmd"}; do
            if [[ -e "$p" ]]; then echo "installed  $p ($(date -r "$p" '+%F %T'))"; else echo "missing    $p"; fi
        done
    done
    exit 0
fi

targets=()
(( skip_tests )) || targets+=(AmpStackTests)
for entry in "${plugins[@]}"; do
    IFS='|' read -r target name dir cmd <<< "$entry"
    targets+=("${target}_VST3")
    [[ -n "$cmd" ]] && targets+=("${target}_Standalone")
done

cmake -S "$root" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DDIESL_LTO=$lto > /dev/null
cmake --build "$build" --target "${targets[@]}"

if (( ! skip_tests )); then
    "$build/plugins/ampstack/AmpStackTests_artefacts/Release/AmpStackTests" | tail -1
fi

mkdir -p "$HOME/.vst3" "$HOME/.local/bin"
for entry in "${plugins[@]}"; do
    IFS='|' read -r target name dir cmd <<< "$entry"
    artefacts="$build/$dir"
    rsync -a --delete "$artefacts/VST3/$name.vst3/" "$HOME/.vst3/$name.vst3/"
    if [[ -n "$cmd" ]]; then
        install -m 755 "$artefacts/Standalone/$name" "$HOME/.local/bin/$cmd"
        echo "Installed $name: ~/.vst3/$name.vst3, ~/.local/bin/$cmd"
    else
        echo "Installed $name: ~/.vst3/$name.vst3"
    fi
done
