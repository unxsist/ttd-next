#!/usr/bin/env bash
# tr-footage: cuts the game's own sound of a clip out of a sound-pass run (script with `filmsound on`; the run records
# from its first audio mark: C:\ttd\captures\<label>\mix.wav and mix.csv). The log names each clip's mark
# ("sound mark N NAME SECONDS"); the csv gives the mark's time. Writes C:\ttd\trailer\clips\<ID>.wav (48 kHz, 24-bit) of
# the clip's length, then prints its loudness.
#   tools/trailer/sound.sh <label> <NAME> <ID> [extra seconds at the end]
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
label="${1:?label}"; name="${2:?name}"; id="${3:?ID}"; extra="${4:-0}"
"$here/../buildpc/brun.sh" "
  \$d = 'C:\\ttd\\captures\\$label'
  \$m = Get-Content \"\$d\\Waybill.log\" | Select-String 'sound mark (\\d+) $name ([0-9.]+)' | Select-Object -Last 1
  if (-not \$m) { 'no sound mark for $name'; exit 2 }
  \$n = \$m.Matches[0].Groups[1].Value; \$len = [double]\$m.Matches[0].Groups[2].Value + $extra
  \$row = Get-Content \"\$d\\mix.csv\" | Where-Object { \$_ -match (',mark m' + \$n + ',') } | Select-Object -First 1
  if (-not \$row) { 'no mark m' + \$n + ' in mix.csv'; exit 2 }
  \$t = [double](\$row.Split(',')[0])
  if (Test-Path 'C:\\ttd\\trailer\\clips\\$id.wav') { 'EXISTS: $id.wav'; exit 3 }
  ffmpeg -hide_banner -loglevel error -y -ss \$t -t \$len -i \"\$d\\mix.wav\" -c:a pcm_s24le 'C:\\ttd\\trailer\\clips\\$id.wav'
  '$id.wav: mark ' + \$n + ' at ' + \$t + ' s, ' + \$len + ' s'
  ffmpeg -hide_banner -i 'C:\\ttd\\trailer\\clips\\$id.wav' -af ebur128=peak=true -f null - 2>&1 | Select-String '    I:|    Peak:' | ForEach-Object { \$_.Line.Trim() }
" 2>&1 | tail -4
