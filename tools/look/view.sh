#!/usr/bin/env bash
# Half-size copies of a run's stills for a quick look: tools/look/view.sh <label> <out dir>
set -euo pipefail
cd "$(dirname "$0")/../.."
label="${1:?label}"; out="${2:?out dir}"; mkdir -p "$out"
for f in game/Saved/cycles/"$label"/[0-9]*.jpg; do
  ffmpeg -y -loglevel error -i "$f" -vf scale=1280:-1 -q:v 4 "$out/${label}_$(basename "$f")"
done
ls "$out" | grep "^${label}_"
