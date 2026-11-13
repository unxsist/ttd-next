#!/usr/bin/env bash
# The rail review runs, from the packaged build that is already on the build PC (tools/buildpc/ue-package.sh).
#   tools/rail/review.sh captures     the five review shots on Hollowbrook, each recorded in-engine; frames pulled
#   tools/rail/review.sh stills       stills of the rail test layout (turnouts, the 7 m curve, the tunnel ...)
#   tools/rail/review.sh perf         frame times on Hollowbrook at two of the shots, and on the test layout
#   tools/rail/review.sh stress       spike 3: 3,000 trains, far and near
#   tools/rail/review.sh spline       spike 2's comparison: the same loop as spline mesh components
# Set the UE_* variables of tools/buildpc/ue-common.sh first. Results: game/Saved/cycles/rail-*/ (not
# in git); the videos stay on the build PC under $UE_CAPTURE_DIR.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; repo="$(cd "$here/../.." && pwd)"
cycle="$repo/tools/buildpc/ue-cycle.sh"
one="$repo/game/Content/Data/shots/rail_single.txt"
tune="$repo/game/Content/Data/shots/rail_review_tune.txt"
what="${1:-captures}"
case "$what" in
  captures)
    # On the game's map (Hollowbrook). "captures test" records the same shots on the rail test layout.
    extra=""; tag=""; [[ "${2:-}" == test ]] && { extra="-rail=test"; tag="-test"; }
    for spec in "pullaway 20 2 6 9 12 14 16 17.5 19" "junction 13 3 6 8 10 12" "curve 13 3 6 9 12" "pass 13 3 5 7 9 11" "viaduct 14 3 6 9 12"; do
      set -- $spec; name="$1"; secs="$2"; shift 2
      "$cycle" "rail-$name$tag" capture "$secs" --no-package --shots "$one" --tune "$tune" $extra "-railshot=$name" | tail -4
      "$here/frames.sh" "rail-$name$tag" --sheet 4x3 "$@"
    done ;;
  stills)
    "$cycle" rail-stills shots 0 --no-package --shots "$repo/game/Content/Data/shots/rail_review.txt" --tune "$tune" --pull all -rail=test | tail -4 ;;
  perf)
    for name in curve pullaway; do
      "$cycle" "rail-perf-$name" perf 25 --no-package --shots "$one" --tune "$tune" "-railshot=$name" | tail -6
    done
    "$cycle" rail-perf-test-curve perf 25 --no-package --shots "$one" --tune "$tune" -rail=test -railshot=curve | tail -6 ;;
  stress)
    "$cycle" rail-stress perf 40 --no-package --shots "$one" -rail=stress -railshot=stress | tail -8
    "$cycle" rail-stress-near perf 30 --no-package --shots "$one" -rail=stress -railshot=stressnear | tail -8
    "$cycle" rail-stress-still shots 0 --no-package --shots "$one" -rail=stress -railshot=stress --pull all | tail -4 ;;
  spline)
    t="$(mktemp)"; cat "$tune" > "$t"; echo "rail.technique = 1" >> "$t"
    "$cycle" rail-perf-spline perf 25 --no-package --shots "$one" --tune "$t" -rail=test -railshot=curve | tail -6
    rm -f "$t" ;;
  *) echo "captures [test] | stills | perf | stress | spline"; exit 2 ;;
esac
