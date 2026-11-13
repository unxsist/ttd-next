#!/usr/bin/env bash
# Builds the interface checkout on the build PC (tools/buildpc/ue-build.sh with the interface's environment), keeps
# its compiler at normal priority meanwhile, and prints every compiler error (the shared script stops at 40 lines).
#   tools/ui/ue_build.sh [--game]
here="$(cd "$(dirname "$0")" && pwd)"
source "$here/ue-env.sh"
"$here/ue_prio.sh" >/dev/null 2>&1 &
if "$here/../buildpc/ue-build.sh" "$@" >/tmp/ue_ui_build.$$ 2>&1; then
  tail -3 /tmp/ue_ui_build.$$; rm -f /tmp/ue_ui_build.$$; exit 0
fi
"$here/../buildpc/brun.sh" 'Get-Content "C:\dev\ttd-next-ui\game\Saved\build.log" | Select-String -Pattern "error C|error LNK|fatal error|: error" | ForEach-Object { $l = $_.Line -replace "^.*\\Source\\", ""; $l.Substring(0, [Math]::Min(400, $l.Length)) } | Select-Object -Unique | Select-Object -First 120'
tail -2 /tmp/ue_ui_build.$$; rm -f /tmp/ue_ui_build.$$; exit 1
