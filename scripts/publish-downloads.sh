#!/usr/bin/env bash
# Publishes the per-plugin zips (and the Windows installer) of a build to the download page on diesl.cz.
#
#   scripts/publish-downloads.sh [run id]          (default: the newest successful Build run on GitHub)
#   scripts/publish-downloads.sh --from <dir>      a local build: the out dir of scripts/package-plugins.py
#                                                  (with manifest.json), e.g. dist/linux or a copy from the Windows PC
#
# Fetches the downloads-<os> artifacts of the run (gh run download), or takes the folder, and puts them on the server in
# ~/Developing/Moje/diesl-downloads/<os>/ (zips + manifest.json). diesl-web copies them into the site on its next
# deploy (scripts/downloads-sync.mjs), so run `npm run deploy` there afterwards.
# Only the systems the run built are replaced; the others stay as they were.
set -euo pipefail

SERVER=nikolas@nikolas-debian.tail907e3f.ts.net
DEST=Developing/Moje/diesl-downloads

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
if [[ "${1:-}" == --from ]]; then
  src="${2:?--from needs a folder}"
  os="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["os"])' "$src/manifest.json")"
  mkdir -p "$tmp/downloads-$os"
  cp -a "$src/." "$tmp/downloads-$os/"
  rm -f "$tmp/downloads-$os/"*.iss
else
  run="${1:-$(gh run list --workflow build.yml --status success -L 1 --json databaseId -q '.[0].databaseId')}"
  [[ -n "$run" ]] || { echo "no successful Build run" >&2; exit 1; }
  gh run download "$run" --pattern 'downloads-*' --dir "$tmp"
fi

for dir in "$tmp"/downloads-*; do
  os="${dir##*/downloads-}"
  [[ -f "$dir/manifest.json" ]] || { echo "$dir: no manifest.json" >&2; exit 1; }
  echo "== $os ($(python3 -c 'import json,sys; m=json.load(open(sys.argv[1])); print(m["version"], len(m["files"]), "plugins")' "$dir/manifest.json"))"
  if [[ "$(hostname)" == nikolas-debian ]]; then
    mkdir -p "$HOME/$DEST/$os"
    rsync -a --delete "$dir/" "$HOME/$DEST/$os/"
  else
    ssh "$SERVER" mkdir -p "$DEST/$os"
    rsync -a --delete "$dir/" "$SERVER:$DEST/$os/"
  fi
done
echo "Done. Deploy diesl-web to put them online."
