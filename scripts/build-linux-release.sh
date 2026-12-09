#!/usr/bin/env bash
# Builds the Linux release locally, without GitHub, in an Ubuntu 24.04 container: binaries built on this machine
# (CachyOS, glibc 2.44) would not load on most other distributions, the container's glibc 2.38 runs on Ubuntu 24.04,
# Debian 13, Fedora 39 and newer. Output: dist/linux (zips + manifest.json), then
#   scripts/publish-downloads.sh --from dist/linux
#
#   scripts/build-linux-release.sh [version]      (default: YYYY-MM-DD-<commit>)
#   JOBS=3 scripts/build-linux-release.sh         how many compile jobs (default 4, keep the PC usable)
#
# Needs docker or podman. The container build tree stays in build-linux-release/ (gitignored) so the next run is
# incremental. Runs the tests before packaging.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."

engine=$(command -v podman || command -v docker || true)
[[ -n "$engine" ]] || { echo "needs docker or podman" >&2; exit 1; }
version="${1:-$(date +%F)-$(git rev-parse --short=7 HEAD)}"
jobs="${JOBS:-4}"
image=diesl-audio-build:ubuntu24.04

"$engine" build -q -t "$image" - <<'DOCKERFILE' >/dev/null
FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends build-essential cmake ninja-build git python3 \
      binutils xvfb xauth ca-certificates \
      libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev \
      libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev \
      libxrandr-dev libxrender-dev libglu1-mesa-dev mesa-common-dev libcurl4-openssl-dev \
    && rm -rf /var/lib/apt/lists/*
DOCKERFILE

nice -n 19 "$engine" run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -e CI=1 -v "$PWD:/src" -w /src "$image" bash -ec "
  cmake -S . -B build-linux-release -G Ninja -DCMAKE_BUILD_TYPE=Release
  cmake --build build-linux-release --parallel $jobs
  AMPSTACK_HOME=/tmp/ampstack-home xvfb-run -a build-linux-release/plugins/ampstack/AmpStackTests_artefacts/Release/AmpStackTests
  rm -rf dist/linux
  python3 scripts/package-plugins.py build-linux-release dist/linux linux '$version'
"
echo "dist/linux ready ($version). Publish: scripts/publish-downloads.sh --from dist/linux"
