#!/usr/bin/env bash
# The demo railway as a saved game (the notes of step demo-railway). Builds core/tests/scripts/demo-railway.txt headless on
# the build PC (up to its "proof" section), lets the trains run a few game minutes so they are spread out along the lines,
# saves demo.wbsave and copies it into the build PC checkout that is packaged, as game/Content/Data/demo.wbsave. The Data
# folder is staged into the package as loose files (DefaultGame.ini: DirectoriesToAlwaysStageAsNonUFS=(Path="Data"),
# like tune.txt), so the packaged game finds it at Wb::DataDir() / demo.wbsave. Generated, never committed.
#
#   tools/game/make_demo.sh [--minutes M] [--checkout C:/dev/ttd-next] [--label L] [--pull]
#
#   --minutes   game minutes to run before saving (default 4: every train is out on the line, none just leaving a depot)
# --checkout the build PC checkout to put it in (default: $UE_BEAST_DIR, else C:/dev/ttd-next, the one package.sh uses)
#   --pull      also copy it back to core/out/demo.wbsave here
# The save needs a game built from a core with step 1c's signals (branch day-signals-core or later): its signals and
# trains are in the save's SIG2 block.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(git rev-parse --show-toplevel)"
cd "$repo"
minutes=4; checkout="${UE_BEAST_DIR:-C:/dev/ttd-next}"; label=make-demo; pull=0
while [[ $# -gt 0 ]]; do
  case "$1" in
    --minutes) minutes="$2"; shift 2 ;;
    --checkout) checkout="$2"; shift 2 ;;
    --label) label="$2"; shift 2 ;;
    --pull) pull=1; shift ;;
    *) echo "unknown: $1"; exit 2 ;;
  esac
done
src=core/tests/scripts/demo-railway.txt
tmp=core/tests/scripts/make-demo.run.txt   # shipped by core-run (an untracked file under core/); removed afterwards
trap 'rm -f "$repo/$tmp"' EXIT
sed '/^# ---- proof/,$d' "$src" > "$tmp"
ticks=$((minutes * 60 * 30))
cat >> "$tmp" <<EOS
# make_demo.sh: run $minutes game minutes, then save
watch $ticks
expect watch crashes 0
expect watch deadlocks 0
expect watch lost 0
save core/out/demo.wbsave
hash
EOS
ws="C:/ttd/ws/core-$label"
"$repo/tools/buildpc/brun.sh" "New-Item -ItemType Directory -Force '$ws/core/out' | Out-Null" >/dev/null 2>&1 || true
args=(--label "$label")
[[ $pull == 1 ]] && args+=(--pull core/out/demo.wbsave)
out=$("$repo/tools/buildpc/core-run.sh" "${args[@]}" headless --script "$tmp" 2>&1) || { echo "$out" | tail -20; echo "make_demo: the headless run FAILED"; exit 1; }
echo "$out" | grep -E "^watch|^saved|^hash|FAILED" || true
if echo "$out" | grep -q "FAILED"; then echo "make_demo: an expectation FAILED; nothing copied"; exit 1; fi
copied=$("$repo/tools/buildpc/brun.sh" "
  \$d = '$checkout/game/Content/Data'
  if (-not (Test-Path \$d)) { 'make_demo: no ' + \$d; exit 1 }
  Copy-Item '$ws/core/out/demo.wbsave' (Join-Path \$d 'demo.wbsave') -Force
  'make_demo: ' + (Get-Item (Join-Path \$d 'demo.wbsave')).Length + ' bytes in ' + \$d
" 2>&1 | grep -v -i "post-quantum\|store now\|server may need" || true)
echo "$copied"
# Loudly: package.sh stops when the save did not land in the checkout.
echo "$copied" | grep -q "^make_demo: [0-9]* bytes in" || { echo "make_demo: the save was NOT copied into $checkout"; exit 1; }
