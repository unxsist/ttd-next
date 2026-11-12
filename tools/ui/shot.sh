#!/bin/bash
# Capture one prototype screen with headless Chromium: tools/ui/shot.sh <out.png> '<query string>' [width height]
# Example: tools/ui/shot.sh /tmp/hud.png 'theme=dark&open=lines,vehicle:e3' 2560 1440
set -eu
cd "$(dirname "$0")/../.."
out=$1; query=${2:-}; w=${3:-2560}; h=${4:-1440}
chromium --headless --hide-scrollbars --force-device-scale-factor=1 --window-size=$w,$h --virtual-time-budget=4000 \
  --allow-file-access-from-files --enable-logging=stderr --v=0 \
  --screenshot="$out" "file://$PWD/ui/prototype/index.html?capture&$query" 2>&1 | grep -E "CONSOLE|Uncaught|ERROR:.*js" | head -20 || true
