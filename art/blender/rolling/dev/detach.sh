#!/usr/bin/env bash
# Runs Blender scripts on the build PC detached from SSH (a WMI-created cmd chain plus a keep-awake), for runs over ~25 minutes.
#   art/blender/rolling/dev/detach.sh <job> "<script> <args...>" ["<script> <args...>" ...]
# Uploads changed art/ files like bl.sh (label rolling), writes C:\ttd\ws\rolling\<job>.cmd, starts it, returns at once.
# Poll:  art/blender/rolling/dev/detach.sh --poll <job>      (tail of the log; "chain done" when finished)
# Pull:  art/blender/rolling/dev/detach.sh --pull <dir under art/out/rolling>
set -euo pipefail
cd "$(dirname "$0")/../../../.."
label=rolling; ws="C:/ttd/ws/$label"; wsw='C:\ttd\ws\rolling'
if [[ "$1" == --poll ]]; then ssh buildpc "powershell -NoProfile -Command \"Get-Content $wsw\\$2.log -Tail ${3:-8}\"" 2>/dev/null; exit; fi
if [[ "$1" == --sidecars ]]; then   # pull the sidecars of the given ids (and their parts: <id>*.json) into art/export/rolling
  shift
  if [[ $# -gt 1 ]]; then for id in "$@"; do "$0" --sidecars "$id"; done; exit; fi
  pats="'$1*.json'"
  ssh buildpc "powershell -NoProfile -Command \"Set-Location 'C:/ttd/export/rolling'; \$f=@(Get-ChildItem -File -Include $pats -Path * | ForEach-Object { \$_.Name }); if (\$f.Count) { [IO.File]::WriteAllLines('C:/ttd/export/rolling/.pull_trains.txt', \$f); tar -cf - -T .pull_trains.txt } else { tar -cf - --files-from NUL }\"" 2>/dev/null | tar -xvf - -C art/export/rolling; exit; fi
if [[ "$1" == --pull ]]; then mkdir -p "art/out/$label/$2"; ssh buildpc "tar -cf - -C $ws/art/out/$label $2" | tar -xf - -C "art/out/$label"; exit; fi
job="$1"; shift
stamp="art/.sync/$label"; new="$stamp.new"; touch "$new"; list=$(mktemp)
find art -type f -newer "$stamp" -not -path 'art/out/*' -not -path 'art/work/*' -not -path 'art/export/*' -not -path 'art/.sync/*' -not -name '*.pyc' > "$list"
[[ -s "$list" ]] && tar -czf - -T "$list" | ssh buildpc "tar -xzf - -C $ws"
rm -f "$list"; mv "$new" "$stamp"
cmd=$(mktemp)
{
  printf '@echo off\r\ncd /d %s\r\nset TTD_EXPORT=C:\\ttd\\export\r\nset TTD_OUT=art\\out\\%s\r\nset TTD_LABEL=%s\r\n' "$wsw" "$label" "$label"
  printf 'echo start %%DATE%% %%TIME%% > %s\\%s.log\r\n' "$wsw" "$job"
  for s in "$@"; do
    script="${s%% *}"; rest="${s#"$script"}"
    printf '"C:\\Program Files\\Blender Foundation\\Blender 5.2\\blender.exe" -b --factory-startup --python-exit-code 1 --python %s --%s >> %s\\%s.log 2>&1\r\n' "${script//\//\\}" "$rest" "$wsw" "$job"
    printf 'echo exit %%ERRORLEVEL%% %%TIME%% >> %s\\%s.log\r\n' "$wsw" "$job"
  done
  printf 'echo chain done %%TIME%% >> %s\\%s.log\r\n' "$wsw" "$job"
} > "$cmd"
scp -q "$cmd" "buildpc:$ws/$job.cmd"; rm -f "$cmd"
ka="\$f='$wsw\\$job.log'; Add-Type -Name P -Namespace W -MemberDefinition '[DllImport(\"kernel32.dll\")] public static extern uint SetThreadExecutionState(uint e);'; Start-Sleep 20; for(\$i=0;\$i -lt 1440;\$i++){ [W.P]::SetThreadExecutionState(0x80000001) | Out-Null; if((Test-Path \$f) -and (Select-String -Path \$f -Pattern 'chain done' -Quiet)){break}; Start-Sleep 30 }"
printf '%s' "$ka" | ssh buildpc "powershell -NoProfile -Command \"\$input | Set-Content $wsw\\$job.keepawake.ps1\""
tools/buildpc/brun.sh "\$a = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{CommandLine='cmd.exe /c $wsw\\$job.cmd'; CurrentDirectory='$wsw'}; 'chain pid ' + \$a.ProcessId; \$b = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{CommandLine='powershell -NoProfile -ExecutionPolicy Bypass -File $wsw\\$job.keepawake.ps1'; CurrentDirectory='$wsw'}; 'keepawake pid ' + \$b.ProcessId"
