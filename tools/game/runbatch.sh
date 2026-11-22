#!/usr/bin/env bash
# Several scripted runs under one ticket of the build PC's game slot (the runs ride on this script's hold):
#   tools/game/runbatch.sh <label-prefix> [--packaged] <script.txt>...
# Each script runs as tools/game/run.sh <prefix>-<script name> <script> --res 3440x1440 [--packaged]; results under
# art/out/game/<prefix>-<name>/. A summary line per run at the end.
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
source "$here/../buildpc/ue-common.sh"
prefix="${1:?label prefix}"; shift
pk=""; [[ "${1:-}" == --packaged ]] && { pk="--packaged"; shift; }
ue_slot game $$ "runbatch $prefix ($#)" || { echo "no game slot"; exit 1; }
for s in "$@"; do
  n=$(basename "$s" .txt)
  "$here/run.sh" "$prefix-$n" "$s" --res 3440x1440 $pk > "/tmp/runbatch-$prefix-$n.log" 2>&1
  echo "$n: $(tail -1 "$UE_REPO/art/out/game/$prefix-$n/expect.txt" 2>/dev/null || echo 'no expect.txt')"
done
