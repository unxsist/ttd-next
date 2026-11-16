#!/usr/bin/env bash
# vehicles-engine: does a moving train stall and jump? Real-time (perf mode) runs following trains on the bus_feeds_train
# save, old snapshot use against the timed snapshots, at 1x and 3x; prints the motion log (debug.motion_log).
#   tools/vehicles/jitter.sh <tag>
set -uo pipefail
cd "$(dirname "$0")/../.."
export UE_SLOT_EXCLUSIVE=1 UE_SLOT_SHARE=0 UE_BEAST_DIR=C:/dev/ttd-next-sound UE_BUNDLE=ttd-next-sound.bundle UE_SLOT_LABEL=vehicles-engine TMPDIR=${TMPDIR:-$PWD/build/tmp}
tag="${1:?tag}"
tools/buildpc/brun.sh 'Copy-Item C:\dev\ttd-next\game\Content\Data\assets.json C:\dev\ttd-next-sound\game\Content\Data\assets.json.new -Force; Move-Item C:\dev\ttd-next-sound\game\Content\Data\assets.json.new C:\dev\ttd-next-sound\game\Content\Data\assets.json -Force' >/dev/null 2>&1
for v in old new; do for sp in ${SPEEDS:-1 3}; do
  l=ve_${tag}_jit_${v}_${sp}
  tools/rail/run.sh $l perf 50 --shots tools/vehicles/jitter_shots.txt --tune tools/vehicles/tune_jitter_$v.txt --res 3440x1440 -load=${SAVE:-C:/ttd/smoke/v04/bus_feeds_train.wbsave} -speed=$sp >/dev/null
  echo "== $v speed $sp"; grep -h "motion:" game/Saved/cycles/$l/summary.txt | sed 's/^.*LogWb: motion: //' | head -8
done; done
echo "JITTER DONE $tag"
