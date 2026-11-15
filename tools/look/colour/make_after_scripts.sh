#!/usr/bin/env bash
# After a build: one script per era year. A new game on the 4 km decades county in that year, the three views of the
# diagnosis as built (the tuned look with the era's own air and grade), then the same views in the v0.4 look
# (tools/look/colour/looks/shipped.txt) for the side by side. One game per run: a second new game in the same run
# keeps the first one's year.
#   tools/look/colour/make_after_scripts.sh <outdir> [years...]
set -euo pipefail
out="${1:?outdir}"; shift
years="${*:-1905 1935 1965 1995 2030}"
here="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$out"
keyname() { case "$1" in 0) echo Zero;; 1) echo One;; 2) echo Two;; 3) echo Three;; 4) echo Four;; 5) echo Five;; 6) echo Six;; 7) echo Seven;; 8) echo Eight;; 9) echo Nine;; esac; }
apply() { sed -e 's/#.*//' -e '/=/!d' "$1" | while IFS='=' read -r k v; do k="$(echo $k)"; v="$(echo $v | tr ',' ' ')"; echo "console wb.Set $k $v"; done; }
views="town 1892 1876 45 40 900
street 1892 1876 45 40 300
county 2048 2048 45 45 2600"
for yr in $years; do
  f="$out/after_$yr.txt"
  {
    echo "# colour after, $yr: as built, then the v0.4 look"
    echo "capture off"; echo "mode real"; echo "startscreen on"; echo "wait 120"
    echo "xkey N"; echo "wait 90"; echo "expect screen newgame"
    echo "xmouse ui:card_decades"; echo "xclick"; echo "xmouse ui:year"; echo "xclick"
    for i in 1 2 3 4; do echo "xkey BackSpace"; done
    for d in $(echo "$yr" | grep -o .); do echo "xkey $(keyname "$d")"; done
    echo "xmouse ui:pace:Normal"; echo "xclick"; echo "wait 10"
    echo "xkey Enter"; echo "wait 30"; echo "waitfor ingame"; echo "wait 200"; echo "ui off"
    echo "$views" | while read -r name x y b p d; do echo "cam set $x $y $b $p $d"; echo "wait 420"; echo "jshot ${yr}_${name}_built"; done
    apply "$here/looks/shipped.txt"
    echo "$views" | while read -r name x y b p d; do echo "cam set $x $y $b $p $d"; echo "wait 300"; echo "jshot ${yr}_${name}_v04look"; done
    echo "quit"
  } > "$f"
done
ls "$out"
