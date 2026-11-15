#!/usr/bin/env bash
# Look directions side by side: one new game on the 4 km decades county in <year>, the same views, each look applied
# live with wb.Set (no rebuild). Looks are files of "key = value" lines in tools/look/colour/looks/<name>.txt; every
# look starts from the shipped values of the keys any look touches (tools/look/colour/looks/shipped.txt).
#   tools/look/colour/make_look_variants.sh <out.txt> <year> <look>...
set -euo pipefail
out="${1:?out}"; yr="${2:?year}"; shift 2
here="$(cd "$(dirname "$0")" && pwd)"
keyname() { case "$1" in 0) echo Zero;; 1) echo One;; 2) echo Two;; 3) echo Three;; 4) echo Four;; 5) echo Five;; 6) echo Six;; 7) echo Seven;; 8) echo Eight;; 9) echo Nine;; esac; }
apply() { sed -e 's/#.*//' -e '/=/!d' "$1" | while IFS='=' read -r k v; do k="$(echo $k)"; v="$(echo $v | tr ',' ' ')"; echo "console wb.Set $k $v"; done; }
{
  echo "# look directions, $yr: $*"
  echo "capture off"; echo "mode real"; echo "startscreen on"; echo "wait 120"
  echo "xkey N"; echo "wait 90"; echo "expect screen newgame"
  echo "xmouse ui:card_decades"; echo "xclick"; echo "xmouse ui:year"; echo "xclick"
  for i in 1 2 3 4; do echo "xkey BackSpace"; done
  for d in $(echo "$yr" | grep -o .); do echo "xkey $(keyname "$d")"; done
  echo "xmouse ui:pace:Normal"; echo "xclick"; echo "wait 10"
  echo "xkey Enter"; echo "wait 30"; echo "waitfor ingame"; echo "wait 200"; echo "ui off"
  while read -r name x y b p d; do
    echo "cam set $x $y $b $p $d"; echo "wait 420"
    for look in "$@"; do
      apply "$here/looks/${BASE:-shipped}.txt"
      apply "$here/looks/$look.txt"
      echo "wait 45"; echo "jshot ${yr}_${name}_${look}"
    done
  done <<VIEWS
town 1892 1876 45 40 900
street 1892 1876 45 40 300
county 2048 2048 45 45 2600
field 2300 2200 45 40 400
VIEWS
  echo "quit"
} > "$out"
grep -c jshot "$out"
