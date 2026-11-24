#!/usr/bin/env bash
# tr-footage: the eleven smokes of tools/game/package.sh, as editor runs in the tr-footage checkout (3440x1440), one after
# another; prints each one's last expect line and any stand-in. Log: $TR_LOGS/smokes.log (ends with SMOKESDONE).
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; source "$here/env.sh"
repo="$(cd "$here/../.." && pwd)"
for smoke in smoke_1a smoke_1b smoke_world smoke_adjust smoke_1c smoke_demo smoke_chain smoke_age smoke_share smoke_stock smoke_first; do
  extra=(); [[ $smoke == smoke_demo ]] && extra=(-wbdemo)
  UE_RUN_TIMEOUT_S=2400 "$repo/tools/game/run.sh" "tr-$smoke" "$repo/tools/game/scripts/$smoke.txt" --res 3440x1440 "${extra[@]}" > /dev/null 2>&1
  out="$repo/art/out/game/tr-$smoke"
  echo "$smoke: $(tail -1 "$out/expect.txt" 2>/dev/null || echo 'no expect.txt') | stand-ins: $(tr '\n' ' ' < "$out/standins.txt" 2>/dev/null)"
done
