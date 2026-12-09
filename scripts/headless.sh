#!/usr/bin/env bash
# Runs a command on an invisible display, so plugin windows (pluginval's editor tests, standalone apps) never pop up
# on the desktop or steal focus. Uses KWin's virtual backend (KDE, nothing to install): one nested headless session
# per call, which ends together with the command (no leftover processes or displays).
#
#   scripts/headless.sh pluginval --strictness-level 8 --validate "build/.../Diesl Synth.vst3"
set -euo pipefail
[[ $# -gt 0 ]] || { echo "usage: $0 <command> [args...]" >&2; exit 2; }
command -v kwin_wayland >/dev/null || { echo "kwin_wayland not found (KDE); use --skip-gui-tests instead" >&2; exit 1; }

runner="$(mktemp)"
status="$(mktemp)"
trap 'rm -f "$runner" "$status"' EXIT
{
  echo '#!/usr/bin/env bash'
  printf 'cd %q\n' "$PWD"
  printf '%q ' "$@"
  printf '\necho $? > %q\n' "$status"
} > "$runner"
chmod +x "$runner"
socket="diesl-headless-$$"
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY \
  kwin_wayland --virtual --xwayland --no-lockscreen --socket "$socket" --exit-with-session="$runner" 2>/dev/null
exit "$(cat "$status" 2>/dev/null || echo 1)"
