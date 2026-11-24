#!/usr/bin/env bash
# tr-footage: one capture run on the build PC in the tr-footage checkout, at 3440x1440, detached, with the game's sound recorded
# from the first `console wb.Set audio.mark N` (C:\ttd\captures\<label>\mix.wav and mix.csv: the marks' times).
#   tools/trailer/run.sh <label> <script>      (log: $TR_LOGS/<label>.log, ends with RUNDONE)
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; source "$here/env.sh"
label="${1:?label}"; script="${2:?script}"
logs="${TR_LOGS:-/tmp/tr-footage-logs}"; mkdir -p "$logs"
setsid nohup bash -c "UE_RUN_TIMEOUT_S=3000 '$here/../game/run.sh' '$label' '$script' --res 3440x1440 --sound -wbaudioquiet=40 '-wbaudiorec=C:\\ttd\\captures\\$label\\mix.wav' -wbaudiorecmark > '$logs/$label.log' 2>&1; echo RUNDONE >> '$logs/$label.log'" < /dev/null > /dev/null 2>&1 & disown
echo "queued $label: $logs/$label.log"
