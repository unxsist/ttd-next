#!/usr/bin/env bash
# Runs Blender scripts on the build PC in a process that survives this session (WMI-created, see the build PC notes):
#   art/blender/village/dev/village_wmi_chain.sh <label> <tag> -- <script> [args] -- <script> [args] ...
# 1. uploads changed files under art/ exactly as bl.sh does (stamp art/.sync/<label>)
# 2. writes C:\ttd\ws\<label>\<tag>.cmd running the scripts in a row, logging to <tag>.log, ending with "chain done"
# 3. starts it with Invoke-CimMethod Win32_Process Create and returns at once.
# Poll: tools/buildpc/brun.sh "Get-Content C:\ttd\ws\<label>\<tag>.log -Tail 20"
# Pull:  art/blender/village/dev/village_wmi_chain.sh --pull <label>
set -euo pipefail
cd "$(dirname "$0")/../../../.."
here=tools/buildpc
if [[ "${1:-}" == "--pull" ]]; then
  label="$2"; mkdir -p "art/out/$label"
  ssh -o ConnectTimeout=10 buildpc "tar -cf - -C C:/ttd/ws/$label art/out/$label" 2>/dev/null | tar -xf - 2>/dev/null || true
  ssh -o ConnectTimeout=10 buildpc "powershell -NoProfile -Command \"Set-Location 'C:/ttd/export'; \$f=@(Get-ChildItem -Recurse -File -Filter *.json | ForEach-Object { (Resolve-Path -Relative \$_.FullName).Substring(2).Replace('\\','/') }); [IO.File]::WriteAllLines('C:/ttd/export/.pull_village.txt', \$f); tar -cf - -T .pull_village.txt\"" 2>/dev/null | tar -xf - -C art/export 2>/dev/null || true
  exit 0
fi
label="$1"; tag="$2"; shift 2; [[ "${1:-}" == "--" ]] && shift
ws="C:/ttd/ws/$label"
mkdir -p art/.sync
stamp="art/.sync/$label"; new="$stamp.new"; touch "$new"; list=$(mktemp)
if [[ -f "$stamp" ]]; then
  find art -type f -newer "$stamp" -not -path 'art/out/*' -not -path 'art/work/*' -not -path 'art/export/*' -not -path 'art/.sync/*' -not -name '*.pyc' > "$list"
else
  find art -type f -not -path 'art/out/*' -not -path 'art/work/*' -not -path 'art/export/*' -not -path 'art/.sync/*' -not -name '*.pyc' > "$list"
fi
[[ -s "$list" ]] && tar -czf - -T "$list" | ssh -o ConnectTimeout=10 buildpc "tar -xzf - -C $ws"
rm -f "$list"; mv "$new" "$stamp"
cmd=$(mktemp)
{
  echo "@echo off"
  echo "cd /d C:\\ttd\\ws\\$label"
  echo "set TTD_EXPORT=C:\\ttd\\export"
  echo "set TTD_OUT=art\\out\\$label"
  echo "set TTD_LABEL=$label"
  echo "if not exist art\\out\\$label mkdir art\\out\\$label"
  echo "echo start %TIME% > $tag.log"
  args=()
  flush() {
    if [[ ${#args[@]} -gt 0 ]]; then
      s="${args[0]//\//\\}"; rest="${args[*]:1}"
      echo "echo === $s $rest %TIME% >> $tag.log"
      echo "\"C:\\Program Files\\Blender Foundation\\Blender 5.2\\blender.exe\" -b --factory-startup --python-exit-code 1 --python $s -- $rest >> $tag.log 2>&1"
      echo "echo exit %ERRORLEVEL% %TIME% >> $tag.log"
    fi
    args=()
  }
  for a in "$@"; do if [[ "$a" == "--" ]]; then flush; else args+=("$a"); fi; done; flush
  echo "echo chain done %TIME% >> $tag.log"
} | sed 's/$/\r/' > "$cmd"
cat "$cmd" | ssh -o ConnectTimeout=10 buildpc "powershell -NoProfile -Command \"\$input | Set-Content -Path C:/ttd/ws/$label/$tag.cmd\""
rm -f "$cmd"
$here/brun.sh "\$r = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{CommandLine='cmd.exe /c C:\\ttd\\ws\\$label\\$tag.cmd'; CurrentDirectory='C:\\ttd\\ws\\$label'}; 'started pid ' + \$r.ProcessId + ' rc ' + \$r.ReturnValue"
