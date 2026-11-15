#!/usr/bin/env bash
# The v0.4 smoke on a package: each mode's save (made now, with main's own core, by its owner's maker), loaded in the
# packaged game, framed from the game camera, frame times and memory measured, the proof checked; then the
# player-facing scripts. Results per run in art/out/ui/ue/v04-<name>/ (stills, expect.txt, perf.json, watch.txt).
#   UE_GAME_DIR=C:/Games/WaybillTest tools/smoke/v04/run.sh [saves|scripts|all] [only-this-name]
# The table in tools/smoke/v04/README.md gives each save's camera ("x y metres", tiles) and proof (script checks,
# several separated by ";").
set -uo pipefail
cd "$(dirname "$0")/../../.."
what="${1:-all}"; only="${2:-}"
work="${SMOKE_WORK:-$HOME/.cache/ttd-smoke/v04}"      # on disk, not the /tmp RAM disk
mkdir -p "$work/saves" "$work/scripts"
remote='C:\ttd\smoke\v04'
specs=()

if [[ "$what" == saves || "$what" == all ]]; then
  ssh buildpc "if not exist $remote mkdir $remote" >/dev/null 2>&1
  # The saves must load in the package: core and content from the commit the build PC's checkout packaged, makers from main
  rev=$(ssh buildpc "git -C C:/dev/ttd-next rev-parse HEAD" 2>/dev/null | tr -d '\r' | tail -1)
  snap="$work/snap-${rev:0:10}"
  if [[ ! -d "$snap" ]]; then mkdir -p "$snap"; git archive "$rev" core content tools/mapgen | tar -x -C "$snap"; fi
  rm -rf "$snap/tools/smoke/v04"; mkdir -p "$snap/tools/smoke"; cp -r tools/smoke/v04 "$snap/tools/smoke/"
  echo "makers build against ${rev:0:10} (the packaged core)"
  # rows of the README table: | `name` | owner | shows | camera | proof |
  while IFS='|' read -r _ name owner shows cam proof _; do
    name=$(echo "$name" | tr -d ' `'); cam=$(echo "$cam" | xargs)
    [[ -z "$name" || "$name" == Save || "$name" == ---* ]] && continue
    [[ -n "$only" && "$name" != "$only" ]] && continue
    maker="tools/smoke/v04/$name.sh"
    if [[ ! -x "$maker" && ! -f "$maker" ]]; then echo "$name: NO MAKER ($maker)"; continue; fi
    echo "[$(date +%H:%M:%S)] $name: making the save with main's core"
    if ! ( cd "$snap" && timeout 600 bash "$maker" "$work/saves" ) > "$work/$name.make.log" 2>&1 || [[ ! -s "$work/saves/$name.wbsave" ]]; then
      echo "$name: MAKER FAILED"; tail -5 "$work/$name.make.log" | sed 's/^/    /'; continue
    fi
    scp -q "$work/saves/$name.wbsave" "buildpc:C:/ttd/smoke/v04/$name.wbsave" || { echo "$name: copy to the build PC failed"; continue; }
    read -r cx cy cd <<< "$cam"
    x=$(( ${cx:-128} * 8 + 4 )); y=$(( ${cy:-128} * 8 + 4 )); d=${cd:-400}
    # ships and aircraft: Engine C's follow camera keeps the first one in view (a plane through its landing)
    follow=""
    case "$name" in *airport*) follow="-modesfollow=air:600" ;; *ship*|*lock*) follow="-modesfollow=ship:300" ;; esac
    s="$work/scripts/$name.txt"
    {
      echo "# v0.4 smoke: $name ($owner): $shows"
      echo "capture off"; echo "mode real"
      echo "waitfor ingame"; echo "wait 200"
      [[ -z "$follow" ]] && { echo "cam set $x $y 30 42 $d"; echo "wait 300"; }
      echo "jshot ${name}_a"
      echo "perf ${name} 12"
      # the take from the first camera (on the stop or bay), long enough for vehicles to come and go
      if [[ "$name" == *airport* ]]; then echo "film ${name}_take 48 30"; echo "wait 1500"     # a landing comes seldom: ~24 s
      else echo "film ${name}_take 32 25"; echo "wait 850"; fi
      [[ -z "$follow" ]] && { echo "cam set $x $y 120 34 $(( d * 6 / 10 ))"; echo "wait 300"; }
      echo "jshot ${name}_b"
      echo "wait 300"
      proof=$(grep -o '`[^`]*`' <<< "$proof" | tr -d '`' | tr '\n' ';')     # only the checks in backticks
      IFS=';' read -ra checks <<< "$proof"
      for c in "${checks[@]}"; do c=$(echo "$c" | tr -d '`' | xargs); [[ -n "$c" ]] && echo "$c"; done
      echo "jshot ${name}_c"
      echo "quit"
    } > "$s"
    specs+=("${SMOKE_PREFIX:-v04}-$name:$s@-load=$remote\\$name.wbsave${follow:+@$follow}")
  done < <(grep '^| `' "${SMOKE_README:-tools/smoke/v04/README.md}")
fi

if [[ "$what" == scripts || "$what" == all ]]; then
  for s in tools/integration/v04/*.txt; do
    n=$(basename "$s" .txt); [[ -n "$only" && "$n" != "$only" ]] && continue
    specs+=("${SMOKE_PREFIX:-v04}-$n:$s@-wbplainstart")
  done
fi

(( ${#specs[@]} )) || { echo "nothing to run"; exit 0; }
echo "[$(date +%H:%M:%S)] running ${#specs[@]}: ${specs[*]##*/}"
tools/integration/decades_smoke.sh "${specs[@]}"
