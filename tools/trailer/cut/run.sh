#!/bin/bash
# Runs build.py on the build PC as a detached process (WMI, so an SSH drop cannot end it) and follows its log to the end.
#   tools/trailer/cut/run.sh [build.py args]      e.g. --no-small, --only-audio, --version v1
set -u
cd "$(dirname "$0")/../../.."
args="$*"
tools/buildpc/brun.sh "Remove-Item C:\ttd\trailer\cut\build.log -ErrorAction SilentlyContinue; \$r = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{CommandLine='cmd /c python -u C:\ttd\trailer\cut\build.py $args > C:\ttd\trailer\cut\build.log 2>&1'; CurrentDirectory='C:\ttd\trailer\cut'}; 'pid ' + \$r.ProcessId"
seen=0
while true; do
  sleep 15
  out=$(tools/buildpc/brun.sh 'Get-Content C:\ttd\trailer\cut\build.log -ErrorAction SilentlyContinue' 2>/dev/null)
  n=$(printf '%s\n' "$out" | wc -l)
  [ "$n" -gt "$seen" ] && printf '%s\n' "$out" | tail -n +$((seen + 1)) | grep -v '^  \$' | cut -c1-300
  seen=$n
  printf '%s' "$out" | grep -qE '^done$|failed \(|Traceback' && break
done
