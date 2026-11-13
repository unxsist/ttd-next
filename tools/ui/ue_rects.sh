#!/bin/bash
# The box of every element and text run of one prototype screen, as plain lines (the engine's layout is written
# against these): tools/ui/ue_rects.sh '<query string>' ['<css selector>']
# Example: tools/ui/ue_rects.sh 'open=vehicle:e3:orders:pin:1780:60' '.win'
set -eu
cd "$(dirname "$0")/../.."
sel=${2:-#ui}
chromium --headless --hide-scrollbars --force-device-scale-factor=1 --window-size=2560,1440 --virtual-time-budget=5000 \
  --allow-file-access-from-files --dump-dom "file://$PWD/tools/ui/ue_rects.html?capture&$1&sel=$(python3 -c 'import sys,urllib.parse;print(urllib.parse.quote(sys.argv[1]))' "$sel")" 2>/dev/null \
  | python3 -c 'import sys,re,html; d=sys.stdin.read(); m=re.findall(r"<pre id=\"out\"[^>]*>(.*?)</pre>", d, re.S); print(html.unescape(m[-1]) if m else "no output")'
