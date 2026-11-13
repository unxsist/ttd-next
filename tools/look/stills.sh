#!/usr/bin/env bash
# The look's reference stills (game/Content/Data/shots/look_ref.txt), from the look checkout on the build PC.
#   tools/look/stills.sh <label> [--tune <file>] [--list <shot list name>] [--no-build] [game args...]
# Pulls every still as a JPG into game/Saved/cycles/<label>/ and prints the folder.
set -euo pipefail
cd "$(dirname "$0")/../.."
source tools/look/env.sh
label="${1:?label}"; shift
list=look_ref; build=1; pass=()
while [[ $# -gt 0 ]]; do
  case "$1" in
    --list) list="$2"; shift ;;
    --no-build) build=0 ;;
    *) pass+=("$1") ;;
  esac; shift
done
if [[ $build == 1 ]]; then
  tools/buildpc/ue-cycle.sh "$label" shots 0 --editor --pull all "-shotlist=$list" "${pass[@]}"
else
  tools/look/run-nobuild.sh "$label" shots 0 --pull all "-shotlist=$list" "${pass[@]}"
fi
