#!/usr/bin/env bash
# perf-cpu's measured run (docs/perf/README.md): one packaged Test build on the build PC, offscreen at 3440 x 1440 (the game
# thread's cost does not depend on the swap chain; perf-gpu's tools/perf/gate.sh measures the real window), one busy
# region save, the views of the performance gate, a CSV profile per view (CsvProfile Start/Stop around each "perf"),
# the game's own perf rows, memory every 2 s. With --trace an Unreal Insights trace of the whole run instead of numbers.
#
#   tools/perf/cpu/run.sh <label> <year> [--game C:/Games/WaybillPerfCpu] [--trace] [--plane] [--roads] [--res 3440x1440] [game args]
#
# <year> picks C:\ttd\perf\saves\busy_<year>.wbsave and its .json (tools/perf/saves/make.sh). --plane follows the first
# aircraft for the whole run (-modesfollow=air:600) instead of the view list. Holds both of the build PC's Unreal slots and
# C:\ttd\locks\player.lock (quiet the build PC) for the run, then gives them back. Results in art/out/perf/<label>/:
# perf.json (the game's rows), csv/*.csv (one per view, in order), mem.csv, summary; then tools/perf/cpu/report.py.
set -uo pipefail
cd "$(dirname "$0")/../../.."
label="${1:?label}"; year="${2:?year}"; shift 2
game="C:/Games/WaybillPerfCpu"; res=3440x1440; trace=0; plane=0; roads=0; place=0; extra=""
while [[ $# -gt 0 ]]; do
  case "$1" in
    --game) game="$2"; shift ;; --res) res="$2"; shift ;; --trace) trace=1 ;; --plane) plane=1 ;; --roads) roads=1 ;; --place) place=1 ;;
    *) extra="$extra $1" ;;
  esac; shift
done
ssh_() { ssh -o ConnectTimeout=10 -o ServerAliveInterval=30 buildpc "$@" 2> >(grep -v -i "post-quantum\|store now\|server may need" >&2); }
ps_() { local enc; enc=$(printf '%s' "\$ProgressPreference='SilentlyContinue'; $1" | iconv -t UTF-16LE | base64 -w0); ssh_ "powershell -NoProfile -ExecutionPolicy Bypass -EncodedCommand $enc" 2>&1 | grep -v -i "CLIXML\|Objs Version"; }
remote="C:/ttd/captures-perf/$label"; rwin="${remote//\//\\}"; gwin="${game//\//\\}"
out="art/out/perf/$label"; rm -rf "$out"; mkdir -p "$out/csv"; : > "$out/views.txt"
saves='C:\ttd\perf\saves'
# <year> may name a folder of older saves: v1/1965 is C:\ttd\perf\saves\v1\busy_1965 (the "before" of a comparison)
if [[ "$year" == */* ]]; then saves="$saves\\${year%/*}"; year="${year#*/}"; fi
targets=$(ssh_ "type $saves\\busy_$year.json") || { echo "no targets for $year: make the saves (tools/perf/saves/make.sh)"; exit 1; }
echo "$targets" > "$out/targets.json"
read -r cx cy tid px py sx sy <<< "$(python3 -c 'import json,sys; t=json.load(open(sys.argv[1])); c=t["city"]; p=t.get("platform",c); s=t.get("street",c); print(c[0], c[1], t.get("train_id",0), p[0], p[1], s[0], s[1])' "$out/targets.json")"
half=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["map_m"]//2)' "$out/targets.json")

# The views. Each: a CSV profile around the game's own perf row of 20 s, after the view has settled.
script="$out/script.txt"
{
  echo "capture off"; echo "mode real"; echo "waitfor ingame"; echo "wait 900"; echo "fps free"
  view() { echo "console CsvProfile Start"; echo "perf $1 20"; echo "console CsvProfile Stop"; echo "wait 60"; echo "$1" >> "$out/views.txt"; }
  # zooming as a player does (eased, 120 m to 18 km and back) and panning fast at 900 m: one profile each, the game's perf
  # rows per leg (z_out_N, z_in_N, p_N)
  zoom() { echo "console CsvProfile Start"; for k in 1 2 3; do echo "cam to $cx $cy 30 40 18000"; echo "perf z_out_$k 3"; echo "cam to $cx $cy 30 40 120"; echo "perf z_in_$k 3"; done; echo "console CsvProfile Stop"; echo "wait 60"; echo "c_zoom" >> "$out/views.txt"; }
  pan() { echo "cam set $cx $cy 30 42 900"; echo "wait 300"; echo "console CsvProfile Start"; for k in 1 2 3 4; do d=$(( k % 2 == 1 ? 3000 : -3000 )); echo "cam to $((cx + d)) $cy 30 42 900"; echo "perf p_$k 2.5"; done; echo "console CsvProfile Stop"; echo "wait 60"; echo "c_pan" >> "$out/views.txt"; }
  # --place: a station of 48 m, then 300 m of track out of its end, at each of four places, all in one profile with a
  # perf row per placing (pl_N);
  if [[ $place == 1 ]]; then
    echo "console wb.Set build.log_cost 1"
    k=0
    for d in "2000 0" "0 2000" "-2000 0" "0 -2000"; do
      read -r dx dy <<< "$d"; k=$((k + 1)); x=$((cx + dx)); y=$((cy + dy))
      echo "cam set $x $y 30 45 300"; echo "wait 400"
      echo "console CsvProfile Start"
      echo "tool station"; echo "wait 20"; echo "xdrag map:$((x - 48)),$y map:$x,$y 40"; echo "perf pl_${k}_station 3"
      echo "tool track"; echo "wait 20"; echo "xdrag map:$x,$y map:$((x + 300)),$y 60"; echo "perf pl_${k}_track 3"
      echo "tool none"; echo "jshot s_place_$k"
      echo "console CsvProfile Stop"; echo "wait 60"; echo "c_place_$k" >> "$out/views.txt"
    done
    # and the zoom and the fast pan (one ticket of the game slot for all three: the queue is long at night)
    echo "cam set $cx $cy 30 42 760"; echo "wait 300"; zoom; pan
    echo "cam set $px $py 35 38 160"; echo "wait 600"; echo "jshot s_platform"; view c_platform
    # the fields' hedges and walls from 1,200 m and from 450 m (world's chains: a boundary at a shallow angle drawn straight)
    for d in "2000 0" "0 2000" "-2000 0"; do read -r dx dy <<< "$d"; echo "cam set $((cx + dx)) $((cy + dy)) 30 40 1200"; echo "wait 500"; echo "jshot s_fields1200_${dx}_${dy}"; echo "cam set $((cx + dx)) $((cy + dy)) 30 38 450"; echo "wait 300"; echo "jshot s_fields450_${dx}_${dy}"; done
  elif [[ $plane == 1 ]]; then
    view c_plane; echo "wait 300"; view c_plane2
  else
    echo "jshot s_default"; view c_default
    zoom; pan
    echo "cam set $cx $cy 30 40 300"; echo "wait 600"; echo "jshot s_close"; view c_close
    echo "cam set $px $py 35 38 160"; echo "wait 600"; echo "jshot s_platform"; view c_platform
    echo "cam set $sx $sy 20 32 140"; echo "wait 600"; echo "jshot s_street"; view c_street
    echo "console wb.Set cam.dist.max 20000"; echo "cam set $half $half 45 60 20000"; echo "wait 900"; echo "jshot s_out"; view c_out
    echo "cam set $cx $cy 30 42 760"; echo "wait 600"; echo "speed 3"; echo "wait 300"; view c_fast; echo "speed 1"
    [[ "$tid" != "0" ]] && { echo "cam follow t$tid"; echo "wait 600"; view c_train; echo "cam follow off"; }
    # Open country round the biggest town (2 km out each way, 450 m): the fields' hedges and walls.
    for d in "2000 0" "0 2000" "-2000 0" "0 -2000"; do read -r dx dy <<< "$d"; echo "cam set $((cx + dx)) $((cy + dy)) 30 38 450"; echo "wait 400"; echo "jshot s_fields_${dx}_${dy}"; done
    # --roads: the same two views with the road surfaces as geometry (roads-engine's roads.surface)
    if [[ $roads == 1 ]]; then
      echo "console wb.Set roads.surface 1"; echo "cam set $cx $cy 30 42 760"; echo "wait 900"; view c_default_surf
      echo "cam set $cx $cy 30 40 300"; echo "wait 600"; echo "jshot s_close_surf"; view c_close_surf
    fi
  fi
  echo "wait 60"; echo "quit"
} > "$script"

args="-load=$saves\\busy_$year.wbsave"
[[ $plane == 1 ]] && args="$args -modesfollow=air:600"
[[ $trace == 1 ]] && args="$args -trace=cpu,frame,bookmark,log -statnamedevents -tracefile=$rwin\\trace.utrace"
args="$args$extra"

export UE_SLOT_LABEL="${UE_SLOT_LABEL:-perf-cpu}"
tools/buildpc/ue-slot.sh take "$UE_SLOT_LABEL" --slot both --minutes 15 --why "perf-cpu measure $label" || { echo "no slots"; exit 1; }
trap 'ps_ "Remove-Item C:\\ttd\\locks\\player.lock -ErrorAction SilentlyContinue" >/dev/null; tools/buildpc/ue-slot.sh release "$UE_SLOT_LABEL" >/dev/null' EXIT
ps_ "New-Item -ItemType Directory -Force C:\\ttd\\locks | Out-Null; 'perf-cpu $label' | Set-Content C:\\ttd\\locks\\player.lock" >/dev/null
# What else runs (a measurement on a busy the build PC is not one): every Blender and Unreal process, and the CPU.
ps_ "Get-Process blender,UnrealEditor*,Waybill* -ErrorAction SilentlyContinue | Format-Table Id,ProcessName,CPU -AutoSize | Out-String -Width 200; 'cpu ' + (Get-CimInstance Win32_Processor | Measure-Object LoadPercentage -Average).Average + ' %'" | tee "$out/buildpc_before.txt"
ps_ "New-Item -ItemType Directory -Force '$rwin' | Out-Null; Remove-Item -Recurse -Force '$rwin\\*' -ErrorAction SilentlyContinue; Remove-Item -Recurse -Force '$gwin\\Windows\\Waybill\\Saved\\Profiling\\CSV' -ErrorAction SilentlyContinue; exit 0" >/dev/null
scp -q "$script" "buildpc:$remote/script.txt"; scp -q tools/mem/mem_watch.ps1 "buildpc:$remote/" 2>/dev/null
exe=$(ps_ "(Get-ChildItem '$gwin\\Windows\\Waybill\\Binaries\\Win64' -Filter 'Waybill*.exe' | Sort-Object LastWriteTime -Descending | Select-Object -First 1).FullName" | tr -d '\r' | tail -1)
echo "game: $exe ($(ps_ "(Get-Item '$exe').LastWriteTime.ToString('yyyy-MM-dd HH:mm')" | tr -d '\r' | tail -1))"
( ssh_ "powershell -NoProfile -ExecutionPolicy Bypass -File $rwin\\mem_watch.ps1 -Seconds 1500 -Match $(basename "$game") -Out $rwin\\mem.csv" >/dev/null 2>&1 & )
rx=${res%x*}; ry=${res#*x}
ps_ "\$a = @('-RenderOffscreen', '-resx=$rx', '-resy=$ry', '-windowed', '-unattended', '-nosplash', '-nosound', '-log', '-abslog=$rwin\\Waybill.log', '-wbout=$rwin', '-wbuiscript=$rwin\\script.txt', '-csvGpuStats', '-dpcvars=r.GPUStatsEnabled=1,r.GPUCsvStatsEnabled=1') + ('$args'.Trim() -split ' ')
  \$t = Get-Date; \$p = Start-Process '$exe' -ArgumentList \$a -PassThru
  if (-not \$p.WaitForExit(1200000)) { \$p.Kill(); 'TIMEOUT: killed' }
  'run: ' + [int]((Get-Date) - \$t).TotalSeconds + ' s, exit ' + \$p.ExitCode
  \$c = '$gwin\\Windows\\Waybill\\Saved\\Profiling\\CSV'; if (Test-Path \$c) { New-Item -ItemType Directory -Force '$rwin\\csv' | Out-Null; Get-ChildItem \$c -Filter *.csv | Sort-Object LastWriteTime | ForEach-Object -Begin { \$i = 0 } -Process { \$i++; Copy-Item \$_.FullName ('$rwin\\csv\\{0:d2}.csv' -f \$i) } }
  Start-Sleep 4; exit 0" | tee "$out/run.txt"
scp -q "buildpc:$remote/ui/perf.json" "buildpc:$remote/mem.csv" "$out/" 2>/dev/null
scp -q "buildpc:$remote/Waybill.log" "$out/" 2>/dev/null
scp -q "buildpc:$remote/csv/*.csv" "$out/csv/" 2>/dev/null
scp -q "buildpc:$remote/ui/*.jpg" "$out/" 2>/dev/null
[[ $trace == 1 ]] && echo "trace on the build PC: $rwin\\trace.utrace (tools/mem/hitches.sh to list the long frames)"
python3 tools/perf/cpu/report.py "$out" | tee "$out/report.txt"
