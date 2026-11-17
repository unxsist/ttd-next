#!/usr/bin/env bash
# The performance gate, one command (perf-gpu and perf-cpu, quality pass). From the small machine, any checkout:
#
#   tools/perf/gate.sh <label> [--game C:/Games/WaybillPerf] [--scenes region1935,plane1935] [--paths close,out]
#                      [--stills] [--res 3440x1440] [--vsync] [--csv] [--trace] [--settings file.json] [--tune file.txt] [--extra "args"]
#   --tune: a tune overlay (-tune=, e.g. "cvar.r.ScreenPercentage = 67"): try a variant without building
#
# Runs each scene of tools/perf/scenes.txt in the packaged game on the build PC's desktop as the player plays it (borderless at
# 3440 x 1440, the interface on, Ultra unless --settings), under one hold of both Unreal slots and the player lock,
# one scene at a time (each hold at most 15 minutes). Prints the gate's numbers per scene and camera path: frames a
# second (mean and the 1 % low), p99, the worst frame, frames over 25 ms, frames the monitor would get under its
# FreeSync floor (48 Hz), GPU time, peak memory. --csv adds Unreal's per-pass GPU times and per-system game-thread
# columns (needs a Development or Test package). --trace adds an Insights trace (perf-cpu; never in a numbers run).
# --vsync measures with vsync on as the player plays (frames then cap at the refresh); the default is uncapped (headroom).
# Results: art/out/perf/<label>/<scene>/ (report.json, present.csv, mem.csv, timeline.txt, summary.txt).
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; root="$(cd "$here/../.." && pwd)"
label="${1:?label}"; shift
game="C:/Games/WaybillPerf"; scenes=""; paths=""; res=3440x1440; vsync=0; csv=0; trace=0; settings=""; extra=""; tune=""; ab=""; secs_each=""; mode=perf; profgpu=0
while [[ $# -gt 0 ]]; do
  case "$1" in
    --game) game="$2"; shift ;; --scenes) scenes="$2"; shift ;; --paths) paths="$2"; shift ;; --res) res="$2"; shift ;;
    --vsync) vsync=1 ;; --csv) csv=1 ;; --trace) trace=1 ;; --settings) settings="$2"; shift ;; --tune) tune="$2"; shift ;; --ab) ab="$2"; shift ;; --stills) mode=shots ;; --profilegpu) profgpu=1 ;; --seconds) secs_each="$2"; shift ;; --extra) extra="$2"; shift ;;
    *) echo "unknown option $1"; exit 2 ;;
  esac; shift
done
export UE_SLOT_EXCLUSIVE=1   # nothing shares the build PC with a measurement
export UE_SLOT_LABEL="${UE_SLOT_LABEL:-perf-gpu}-$label"   # its own label: a release of one run never drops another run's place (prefix keeps the perf priority)
ssh_() { ssh -n -o ConnectTimeout=10 -o ServerAliveInterval=30 -o LogLevel=ERROR buildpc "$@"; }
ps_() { local enc; enc=$(printf '%s' "\$ProgressPreference='SilentlyContinue'; $1" | iconv -t UTF-16LE | base64 -w0); ssh_ "powershell -NoProfile -ExecutionPolicy Bypass -EncodedCommand $enc" 2>&1 | grep -v -i "post-quantum\|store now\|server may need\|CLIXML\|Objs Version"; }
gwin="${game//\//\\}"
out="$root/art/out/perf/$label"; mkdir -p "$out"
tmp="${TMPDIR:-$root/build/tmp}/perf-$label"; mkdir -p "$tmp"
exeinfo=$(ps_ "Get-ChildItem '$gwin\\Windows\\Waybill\\Binaries\\Win64\\Waybill*.exe' | Sort-Object LastWriteTime -Descending | Select-Object -First 1 | ForEach-Object { \$_.Name + ' of ' + \$_.LastWriteTime.ToString('yyyy-MM-dd HH:mm') }" | tr -d '\r' | tail -1)
echo "gate $label: $game ($exeinfo), $res, vsync $vsync, csv $csv$( [[ -n $settings ]] && echo ", settings $settings")"
buildpc wake --hold "perf-$label" --hours 2 >/dev/null 2>&1 || true

lockon() { ps_ "New-Item -ItemType Directory -Force C:\\ttd\\locks | Out-Null; 'perf $label ' + (Get-Date -Format s) | Set-Content C:\\ttd\\locks\\player.lock; exit 0" >/dev/null; }
lockoff() { ps_ "Remove-Item C:\\ttd\\locks\\player.lock -ErrorAction SilentlyContinue; exit 0" >/dev/null; }
cleanup() { lockoff; "$root/tools/buildpc/ue-slot.sh" release "$UE_SLOT_LABEL" >/dev/null 2>&1; ssh_ "schtasks /delete /tn WbPerf_$label /f" >/dev/null 2>&1; }
trap cleanup EXIT INT TERM
# Quiet: other processes' video memory (Blender jobs waiting at the GPU lock keep theirs), excluding the desktop and
# SignalRGB (part of the player's own setup). Prints "<MB> <names>".
others() { ps_ '$c = (Get-Counter "\GPU Process Memory(*)\Dedicated Usage" -ErrorAction SilentlyContinue).CounterSamples; $mb = 0; $n = @(); foreach ($s in $c) { if ($s.CookedValue -gt 100MB -and $s.InstanceName -match "pid_(\d+)") { $p = Get-Process -Id ([int]$Matches[1]) -ErrorAction SilentlyContinue; if ($p -and ($p.ProcessName -match "^(blender|UnrealEditor.*|ffmpeg)$" -or ($s.CookedValue -gt 500MB -and $p.ProcessName -notmatch "^(dwm|SignalRgb|Waybill.*|explorer)$"))) { $mb += $s.CookedValue / 1MB; $n += $p.ProcessName } } }; "{0:F0} {1}" -f $mb, ($n -join ",")' | tr -d '\r' | tail -1; }
quiet_wait() {   # up to QUIET_MIN minutes (default 3) for others to hold under QUIET_MB (default 2048) of video memory
  local o; for i in $(seq 1 $(( ${QUIET_MIN:-3} * 2 ))); do
    o=$(others); [[ ${o%% *} -lt ${QUIET_MB:-2048} ]] 2>/dev/null && { echo "$o"; return 0; }
    (( i == 1 )) && echo "  waiting for the card to be clear: others hold $o MB" >&2
    sleep 30
  done; echo "$o"; return 1
}

mapfile -t rows < <(grep -v '^\s*#' "$here/scenes.txt" | grep '|')
for row in "${rows[@]}"; do
  IFS='|' read -r name save targets kind <<< "$row"
  name=$(echo $name); save=$(echo $save); targets=$(echo $targets); kind=$(echo $kind)
  [[ -n "$scenes" && ",$scenes," != *",$name,"* ]] && continue
  save="${save//\{GAME\}/$gwin}"
  r="C:\\ttd\\perf\\$label-$name"; rf="C:/ttd/perf/$label-$name"; o="$out/$name"; rm -rf "$o"; mkdir -p "$o"
  args="-Label '$label-$name' -GameDir '$gwin' -Res $res -VSync $vsync -Load '$save'"
  ps_ "New-Item -ItemType Directory -Force '$r' | Out-Null; Remove-Item -Recurse -Force '$r\\*' -ErrorAction SilentlyContinue; exit 0" >/dev/null
  scp -q "$here/session.ps1" "$root/tools/mem/mem_watch.ps1" "buildpc:$rf/"
  case "$kind" in
    paths)
      python3 "$here/paths.py" "$here/$targets" "$tmp/$name.shots.txt" "$paths" ${ab:+--ab "$ab"} ${secs_each:+--seconds "$secs_each"} $([[ $mode == shots ]] && echo --stills) $([[ $profgpu == 1 ]] && echo --profilegpu) | sed 's/^/  /'
      secs=$(python3 -c "import sys; print(int(round(sum(float(l.split('dur=')[1].split()[0]) for l in open(sys.argv[1]) if l.startswith('shot ')))))" "$tmp/$name.shots.txt")
      scp -q "$tmp/$name.shots.txt" "buildpc:$rf/shots.txt"
      # the whole run must fit the 15-minute hold: quiet wait (3 min at most), load (about 2), the paths, the exit
      if (( secs > 540 )); then echo "$name: $secs s of paths does not fit a 15-minute hold (540 s at most); fewer paths or --seconds"; continue; fi
      args="$args -Mode $mode -Shots '$r\\shots.txt' -Seconds $secs -TimeoutSec $( [[ $mode == shots ]] && echo $(( 240 + 15 * $(grep -c '^shot ' "$tmp/$name.shots.txt") )) || echo $(( secs + 210 )) )" ;;
    shots)   # a ready shot list (targets column), e.g. the player's F8 positions (tools/perf/night5/fbshots.py)
      cp "$here/$targets" "$tmp/$name.shots.txt"
      secs=$(python3 -c "import sys; print(int(round(sum(float(l.split('dur=')[1].split()[0]) for l in open(sys.argv[1]) if l.startswith('shot ')))))" "$tmp/$name.shots.txt")
      scp -q "$tmp/$name.shots.txt" "buildpc:$rf/shots.txt"
      secs=$(( secs + 60 ))   # the director counts wall seconds: a run of long frames must not cut the last shots off
      args="$args -Mode $mode -Shots '$r\\shots.txt' -Seconds $secs -TimeoutSec $( [[ $mode == shots ]] && echo $(( 240 + 15 * $(grep -c '^shot ' "$tmp/$name.shots.txt") )) || echo $(( secs + 210 )) )" ;;
    plane)
      printf '%s\n' "# perf gate: the camera follows the first aircraft" "capture off" "mode real" "waitfor ingame" "wait 600" "perf plane_1 30" "quit" > "$tmp/$name.script.txt"
      scp -q "$tmp/$name.script.txt" "buildpc:$rf/script.txt"
      args="$args -Script '$r\\script.txt' -TimeoutSec 420 -Extra '-modesfollow=air:600'" ;;
    *) echo "$name: kind $kind is not run by this script yet"; continue ;;
  esac
  [[ $csv == 1 ]] && args="$args -Csv"
  ex="$extra"
  [[ $trace == 1 ]] && ex="$ex -trace=cpu,frame,bookmark -statnamedevents -tracefile=$r\\trace.utrace"
  # one tune overlay (the game reads one -tune=): the --tune file, plus a shorter settle for stills
  : > "$tmp/$name.tune.txt"; [[ -n "$tune" ]] && cat "$tune" >> "$tmp/$name.tune.txt"
  [[ $mode == shots ]] && printf '\ncapture.still_settle_frames = 60\n' >> "$tmp/$name.tune.txt"
  if [[ -s "$tmp/$name.tune.txt" ]]; then scp -q "$tmp/$name.tune.txt" "buildpc:$rf/tune.txt"; ex="$ex -tune=$r\\tune.txt"; fi
  [[ -n "$ex" ]] && args="$args -Extra '$ex'"
  if [[ -n "$settings" ]]; then scp -q "$settings" "buildpc:$rf/settings.json"; args="$args -Settings '$r\\settings.json'"; fi
  printf '& %s\\session.ps1 %s\r\n' "$r" "$args" > "$tmp/$name.run.ps1"; scp -q "$tmp/$name.run.ps1" "buildpc:$rf/run.ps1"
  # both slots, then the player lock (Blender's GPU lock waits on it), then the run on the session
  "$root/tools/buildpc/ue-slot.sh" take "$UE_SLOT_LABEL" --slot both --minutes 15 --why "perf gate $label $name" >/dev/null || { echo "$name: no slot"; continue; }
  lockon
  q=$(quiet_wait) && noise="" || noise="NOT QUIET: other processes held ${q%% *} MB of video memory (${q#* })"
  echo "[$(date +%H:%M:%S)] $name: running${noise:+ ($noise)}"
  ssh_ "schtasks /create /tn WbPerf_$label /tr \"powershell -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File $r\\run.ps1\" /sc once /st 23:59 /ru %USERNAME% /it /rl highest /f && schtasks /run /tn WbPerf_$label" >/dev/null 2>&1
  for i in $(seq 1 130); do      # 13 minutes at most: the session kills a game past its timeout and still puts everything back
    sleep 6
    ssh_ "if exist $r\\done.txt echo DONE" 2>/dev/null | grep -q DONE && break
  done
  lockoff
  "$root/tools/buildpc/ue-slot.sh" release "$UE_SLOT_LABEL" >/dev/null 2>&1
  ssh_ "schtasks /delete /tn WbPerf_$label /f" >/dev/null 2>&1
  [[ $profgpu == 1 ]] && scp -q "buildpc:$rf/Waybill.log" "$o/Waybill.log"
  for f in report.json frames.csv present.csv mem.csv timeline.txt profile.csv presentmon.out.txt presentmon.err.txt; do scp -q "buildpc:$rf/$f" "$o/" 2>/dev/null; done
  scp -q -r "buildpc:$rf/ui" "$o/" 2>/dev/null
  if [[ $mode == shots ]]; then   # stills as JPG (made on the build PC: a 3440x1440 PNG is 10 MB)
    ps_ "Get-ChildItem '$r\\stills' -Filter *.png | ForEach-Object { & ffmpeg -y -loglevel error -i \$_.FullName -q:v 2 (\$_.FullName -replace '\\.png\$','.jpg') }; exit 0" >/dev/null
    mkdir -p "$o/stills"; scp -q "buildpc:$rf/stills/*.jpg" "buildpc:$rf/stills.txt" "$o/stills/" 2>/dev/null
    echo "  stills: $(ls "$o/stills"/*.jpg 2>/dev/null | wc -l) in $o/stills"; continue
  fi
  ps_ "if (Test-Path '$r\\Waybill.log') { Get-Content '$r\\Waybill.log' | Select-String -Pattern 'LogWb: (graphics|interface: (settings|display|graphics)|run |ui perf|run finished)|Error:|Fatal|Ensure|map did not load|stand-in' | ForEach-Object { \$_.Line.Substring(0, [Math]::Min(400, \$_.Line.Length)) } | Select-Object -Last 40 }" > "$o/summary.txt"
  grep -q "map did not load\|source: stand-in" "$o/summary.txt" && noise="${noise:+$noise; }THE MAP DID NOT LOAD (stand-in): numbers are void"
  q2=$(others)
  { python3 "$here/report.py" "$o" "$name" "$here/$targets"; echo "  others' video memory: before ${q%% *} MB, after ${q2%% *} MB${noise:+  ** $noise **}"; } | tee "$o/numbers.txt"
  [[ -f "$o/profile.csv" ]] && gzip -f "$o/profile.csv"
done
buildpc release "perf-$label" >/dev/null 2>&1 || true
