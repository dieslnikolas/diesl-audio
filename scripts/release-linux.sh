#!/usr/bin/env bash
# The whole Linux release in one go, no GitHub: build in the Ubuntu 24.04 container (with the tests), put the zips
# on the server, deploy diesl.cz. docs/release.md has the steps one by one.
#
#   scripts/release-linux.sh [version]           (default: YYYY-MM-DD-<commit>)
#
# Docker must be running (on this PC: sudo systemctl start docker; stop it again afterwards).
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."

[[ -z "$(git status --porcelain --untracked-files=no)" ]] || { echo "commit your changes first: the version names the commit" >&2; exit 1; }
docker info >/dev/null 2>&1 || command -v podman >/dev/null || { echo "docker is not running: sudo systemctl start docker" >&2; exit 1; }

scripts/build-linux-release.sh "$@"
scripts/publish-downloads.sh --from dist/linux
echo "== deploying diesl.cz"
if [[ "$(hostname)" == nikolas-debian ]]; then
  (cd "$HOME/Developing/Moje/diesl-web" && git pull -q --ff-only && npm run deploy)
else
  ssh nikolas@nikolas-debian.tail907e3f.ts.net 'cd ~/Developing/Moje/diesl-web && git pull -q --ff-only && npm run deploy' | tail -3
fi
echo "Released: https://diesl.cz/cs/music/download/"
