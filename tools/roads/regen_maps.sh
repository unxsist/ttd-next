#!/usr/bin/env bash
# Night 5: every map made again with the generator of this checkout (docs/mechanics/14 section 9). Run from the
# worktree after merging main (track and water change what the generator makes too), then the full ctest.
#   tools/roads/regen_maps.sh [--county] [--showcase] [--regions]      (no flag: all three)
# --county    the five county maps the tests use, written into content/maps/ here (commit them; county --check tests)
# --showcase the showcase games of every year, made on the build PC into C:\ttd\showcase_n5 (not C:\ttd\showcase: copy them
#             over when the branch is merged, so the shipped games and the shipped code agree)
# --regions the 32 km regions of the two playtest games (seed 3 in 2000, seed 7 in 2030) into C:\ttd\n5r_regions, and
#             each map's rule breaks and network count (road_scene --dump)
# New games make their region at start with the same core, so they need nothing here.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
all=1; county=0; showcase=0; regions=0
for a in "$@"; do case "$a" in --county) county=1; all=0 ;; --showcase) showcase=1; all=0 ;; --regions) regions=1; all=0 ;; esac; done
[[ $all == 1 ]] && county=1 && showcase=1 && regions=1
label=night5-roads
if [[ $county == 1 ]]; then
  while read -r out args; do
    pulls=(--pull "content/maps/$out")
    [[ "$args" == *guideway* ]] && pulls+=(--pull content/maps/marlvale_2050_guideway.txt)
    # shellcheck disable=SC2086
    tools/buildpc/core-run.sh --label "$label" "${pulls[@]}" county $args --out "content/maps/$out" --content content --quiet 2>&1 | grep -E 'roads: layout|core-run: exit|error' || true
  done <<'EOF'
marlvale.wbmap --seed 5
marlvale_2050.wbmap --seed 5 --era 2050 --guideway content/maps/marlvale_2050_guideway.txt
marlvale_512.wbmap --seed 5 --size 512
sallowwold.wbmap --seed 9 --coast east
sallowwold_512.wbmap --seed 9 --size 512 --coast east
EOF
  git status --short content/maps
fi
if [[ $regions == 1 ]]; then
  for sy in "3 2000" "7 2030"; do
    set -- $sy
    tools/buildpc/core-run.sh --label "$label" region --seed "$1" --size 4096 --year "$2" --out "C:/ttd/n5r_regions/s$1_$2.wbsave" 2>&1 | grep -E 'places:|roads: |core-run: exit' || true
    tools/buildpc/core-run.sh --label "$label" road_scene --dump content "C:/ttd/n5r_regions/s$1_$2.wbsave" 1 1 2 2 2>&1 | grep -E 'towns on|map 4096' | cut -c1-220 || true
  done
fi
if [[ $showcase == 1 ]]; then
  SHOWCASE_WS='C:\ttd\ws\n5r-showcase' SHOWCASE_OUT='C:\ttd\showcase_n5' SHOWCASE_LANES="${SHOWCASE_LANES:-3}" tools/showcase/make.sh 1850 1905 1935 1965 1995 2030 2048
  echo "showcase: wait for C:\\ttd\\ws\\n5r-showcase\\done_<year>.txt (each year's log in C:\\ttd\\showcase_n5)"
fi
