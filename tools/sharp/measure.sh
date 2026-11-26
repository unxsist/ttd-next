#!/usr/bin/env bash
# s3b-sharp: measures real-time grabs where they are, on the build PC (the frames never come to the small machine), and fetches the
# summary lines and plots. Python with numpy/pillow/matplotlib: a venv in C:\ttd\s3b-sharp\venv.
# tools/sharp/buildpc_measure.sh <capture label> <local out dir> [--vehicle N] [grab names...] (default: every grab)
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
label="${1:?capture label}"; out="${2:?local out dir}"; shift 2
veh=2; names=()
while [[ $# -gt 0 ]]; do case "$1" in --vehicle) veh="$2"; shift ;; *) names+=("$1") ;; esac; shift; done
mkdir -p "$out"
scp -q "$here/grab_measure.py" "$here/grab_strip.py" "buildpc:C:/ttd/s3b-sharp/"
py='C:\ttd\s3b-sharp\venv\Scripts\python.exe'
"$here/../buildpc/brun.sh" "
  \$g = 'C:\\ttd\\captures\\$label\\grab'
  \$names = @($(printf "'%s'," "${names[@]:-}" | sed 's/,$//'))
  if (-not (\$names | Where-Object { \$_ })) { \$names = (Get-ChildItem \$g -Directory).Name }
  New-Item -ItemType Directory -Force \"\$g\\..\\plots\" | Out-Null
  foreach (\$n in \$names) { & '$py' C:\\ttd\\s3b-sharp\\grab_measure.py \"\$g\\\$n\" --vehicle $veh --plot \"\$g\\..\\plots\\\$n.png\" 2>&1 | Select-Object -Last 2 }
" | tee "$out/summary_v$veh.txt"
scp -q "buildpc:C:/ttd/captures/$label/plots/*.png" "$out/" 2>/dev/null || true
