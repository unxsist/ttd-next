#!/usr/bin/env bash
# s3c-sharp: runs a proof script on the branch's package with the fix on or off (fix.mv_prev_reset), real time,
# offscreen, Top, 3440 x 1440, 60 fps cap. The grabs stay on the build PC in C:\ttd\captures\<label>\grab.
#   tools/sharp/s3c_run.sh <label> <script.txt> <0|1>
# Environment: UE_GAME_DIR (default C:/Games/Waybill-s3c-sharp), UE_BEAST_DIR (default C:/dev/ttd-next-s3b-sharp).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
label="${1:?label}"; script="${2:?script}"; fix="${3:?0 or 1}"
export UE_BEAST_DIR="${UE_BEAST_DIR:-C:/dev/ttd-next-s3b-sharp}" UE_SLOT_LABEL="${UE_SLOT_LABEL:-s3c-sharp}"
export UE_GAME_DIR="${UE_GAME_DIR:-C:/Games/Waybill-s3c-sharp}" UE_RUN_TIMEOUT_S="${UE_RUN_TIMEOUT_S:-480}"
tmp="$(mktemp "${TMPDIR:-/tmp}/s3c-XXXXXX.txt")"
{ echo "console wb.Set fix.mv_prev_reset $fix"; cat "$script"; } > "$tmp"
"$here/../game/run.sh" "$label" "$tmp" --res 3440x1440 --packaged -wbcap=60
rm -f "$tmp"
