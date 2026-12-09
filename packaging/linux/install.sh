#!/bin/sh
# Diesl Audio for Linux: installs (or updates) the plugins in this folder for your user, no root needed.
#
#   ./install.sh               VST3 into ~/.vst3, the standalone apps into ~/.local/bin (+ an app menu entry)
#   ./install.sh --uninstall   removes the plugins this folder holds (your presets and sound kits stay)
#
# Updating is the same: download the new zip, unpack it, run ./install.sh again. Your presets, settings and sound
# kits live in ~/.config/DieslAudio and ~/Music/AmpStack and are never touched.
# Other places: VST3_DIR=/path BIN_DIR=/path ./install.sh
set -eu

here=$(cd "$(dirname "$0")" && pwd)
vst3=${VST3_DIR:-$HOME/.vst3}
bin=${BIN_DIR:-$HOME/.local/bin}
apps=${XDG_DATA_HOME:-$HOME/.local/share}/applications
mode=install
case "${1:-}" in
  --uninstall) mode=uninstall ;;
  "") ;;
  *) echo "usage: $0 [--uninstall]" >&2; exit 2 ;;
esac

if [ "$mode" = install ]; then
  # The builds need AVX2 (about 2013 and newer CPUs) and glibc 2.38 (Ubuntu 24.04, Debian 13, Fedora 39 and newer).
  if [ -r /proc/cpuinfo ] && ! grep -qw avx2 /proc/cpuinfo; then
    echo "Warning: this CPU has no AVX2; the plugins will not load on it." >&2
  fi
  glibc=$(getconf GNU_LIBC_VERSION 2>/dev/null | awk '{print $2}')
  if [ -n "$glibc" ] && [ "$(printf '%s\n2.38\n' "$glibc" | sort -V | head -n1)" != 2.38 ]; then
    echo "Warning: glibc $glibc is older than 2.38; the plugins will not load. Ubuntu 24.04 or newer is needed." >&2
  fi
fi

count=0
for bundle in "$here"/VST3/*.vst3; do
  [ -d "$bundle" ] || continue
  name=$(basename "$bundle")
  rm -rf "${vst3:?}/$name"
  if [ "$mode" = install ]; then
    mkdir -p "$vst3"
    cp -R "$bundle" "$vst3/"
    echo "VST3        $vst3/$name"
  else
    echo "removed     $vst3/$name"
  fi
  count=$((count + 1))
done

for app in "$here"/Standalone/*; do
  [ -f "$app" ] || continue
  name=$(basename "$app")
  id=diesl-$(echo "${name#Diesl }" | tr 'A-Z ' 'a-z-')
  rm -f "$bin/$name" "$apps/$id.desktop"
  if [ "$mode" = install ]; then
    mkdir -p "$bin" "$apps"
    cp "$app" "$bin/$name"
    chmod 755 "$bin/$name"
    cat > "$apps/$id.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=$name
Comment=Diesl Audio $name, standalone
Exec="$bin/$name"
Icon=audio-x-generic
Categories=AudioVideo;Audio;
Terminal=false
EOF
    echo "app         $bin/$name"
  else
    echo "removed     $bin/$name"
  fi
done

if [ "$count" -eq 0 ]; then
  echo "No plugins next to this script (expected VST3/*.vst3 in $here)." >&2
  exit 1
fi
if [ "$mode" = install ]; then
  echo
  echo "Done. Rescan the plugins in your DAW (Reaper: Options > Preferences > Plug-ins > VST > Re-scan)."
  case ":$PATH:" in *":$bin:"*) ;; *) [ -d "$here/Standalone" ] && echo "Note: $bin is not in your PATH; the app menu entries work anyway." ;; esac
else
  echo
  echo "Removed. Presets, settings and sound kits stay in ~/.config/DieslAudio and ~/Music/AmpStack."
fi
