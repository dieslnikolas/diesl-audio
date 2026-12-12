#!/bin/sh
# Diesl Audio for macOS: installs (or updates) the plugins in this folder for your user, no admin password needed.
#
#   sh install.sh               VST3 into ~/Library/Audio/Plug-Ins/VST3, AU into ~/Library/Audio/Plug-Ins/Components,
#                               the standalone apps into ~/Applications
#   sh install.sh --uninstall   removes the plugins this folder holds (your presets and sound kits stay)
#
# Run it with "sh install.sh" in Terminal: the plugins are not signed by Apple yet, so macOS would refuse a
# double-clicked script, and it quarantines everything downloaded from a browser. This script lifts that quarantine
# from the copies it installs (xattr -d com.apple.quarantine), which is what lets your DAW load them.
# Updating is the same: download the new archive, unpack it, run sh install.sh again.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
vst3="$HOME/Library/Audio/Plug-Ins/VST3"
au="$HOME/Library/Audio/Plug-Ins/Components"
apps="$HOME/Applications"
mode=install
case "${1:-}" in
  --uninstall) mode=uninstall ;;
  "") ;;
  *) echo "usage: sh $0 [--uninstall]" >&2; exit 2 ;;
esac

count=0
# $1 = source folder in this archive, $2 = bundle suffix, $3 = destination, $4 = label
place() {
  for bundle in "$here/$1"/*"$2"; do
    [ -d "$bundle" ] || continue
    name=$(basename "$bundle")
    rm -rf "${3:?}/$name"
    if [ "$mode" = install ]; then
      mkdir -p "$3"
      cp -R "$bundle" "$3/"
      xattr -dr com.apple.quarantine "$3/$name" 2>/dev/null || true
      printf '%-12s%s\n' "$4" "$3/$name"
    else
      printf '%-12s%s\n' removed "$3/$name"
    fi
    count=$((count + 1))
  done
}
place VST3 .vst3 "$vst3" VST3
place AU .component "$au" AU
place Standalone .app "$apps" app

if [ "$count" -eq 0 ]; then
  echo "No plugins next to this script (expected VST3/*.vst3 in $here)." >&2
  exit 1
fi
# Logic and GarageBand cache the Audio Unit list; this makes them see new or removed ones.
killall -9 AudioComponentRegistrar 2>/dev/null || true
echo
if [ "$mode" = install ]; then
  echo "Done. Rescan the plugins in your DAW (Logic checks the Audio Units by itself on the next start)."
else
  echo "Removed. Presets, settings and sound kits stay."
fi
