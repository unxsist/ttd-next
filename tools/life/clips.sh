#!/usr/bin/env bash
# Records the life review clips, one capture per "## <name>" block of game/Content/Data/shots/life.txt.
#   tools/life/clips.sh [name ...]        (no names: all of them)
# Each lands on the build PC in <UE_CAPTURE_DIR>/life_<name>/capture.mp4 (videos stay there); the contact sheet and the
# log summary come back to game/Saved/cycles/life_<name>/. Uses the editor binary: no packaging.
# Environment: see tools/buildpc/ue-common.sh (use your own UE_BEAST_DIR and UE_CAPTURE_DIR).
set -euo pipefail
cd "$(dirname "$0")/../.."
list=game/Content/Data/shots/life.txt
tmp=$(mktemp -d)
names=()
while IFS= read -r line; do
  if [[ "$line" == "## "* ]]; then name=$(awk '{print $2}' <<<"$line"); names+=("$name"); : > "$tmp/$name.txt"
  elif [[ "$line" == shot* && -n "${name:-}" ]]; then echo "$line" >> "$tmp/$name.txt"; fi
done < "$list"
[[ $# -gt 0 ]] && names=("$@")
for n in "${names[@]}"; do
  [[ -s "$tmp/$n.txt" ]] || { echo "no block '$n' in $list"; continue; }
  secs=$(awk '{for(i=1;i<=NF;i++) if ($i ~ /^dur=/) {sub("dur=","",$i); s+=$i}} END {print s}' "$tmp/$n.txt")
  extra=""; tune=()
  [[ "$n" == platform ]] && extra="-railwarp=130"
  if [[ "$n" == cart ]]; then echo "life.preroll_s = 0" > "$tmp/tune.txt"; tune=(--tune "$tmp/tune.txt"); fi
  echo "=== life_$n: $secs s"
  tools/buildpc/ue-cycle.sh "life_$n" capture "$secs" --editor --shots "$tmp/$n.txt" --res "${LIFE_RES:-1920x1080}" "${tune[@]}" -wbnoui $extra 2>&1 | grep -E "SHARED|otherwise idle|capture.mp4:|error C|Fatal|Ensure|BUILD FAILED" | cut -c1-200 || true
done
rm -rf "$tmp"
