#!/usr/bin/env bash
# Colour diagnosis: one interface script per era year. A new game on the 4 km decades county (Marlvale 4 km) in that
# year, then the same three views (the default view over the largest town, Madderbridge's centre close, the county
# wide), each as shipped, with the grade neutral, and with the grade neutral and the game view's haze off.
#   tools/look/colour/make_era_scripts.sh <outdir> [years...]
set -euo pipefail
out="${1:?outdir}"; shift
years="${*:-1905 1935 1965 1995 2030}"
mkdir -p "$out"
keyname() { case "$1" in 0) echo Zero;; 1) echo One;; 2) echo Two;; 3) echo Three;; 4) echo Four;; 5) echo Five;; 6) echo Six;; 7) echo Seven;; 8) echo Eight;; 9) echo Nine;; esac; }
for yr in $years; do
  f="$out/era_$yr.txt"
  {
    echo "# colour diagnosis, $yr: new game on the 4 km decades county, three views, six looks"
    echo "capture off"; echo "mode real"; echo "startscreen on"; echo "wait 120"
    echo "xkey N"; echo "wait 90"; echo "expect screen newgame"
    echo "xmouse ui:card_decades"; echo "xclick"
    echo "xmouse ui:year"; echo "xclick"
    for i in 1 2 3 4; do echo "xkey BackSpace"; done
    for d in $(echo "$yr" | grep -o .); do echo "xkey $(keyname "$d")"; done
    echo "xmouse ui:pace:Normal"; echo "xclick"; echo "wait 10"
    echo "xkey Enter"; echo "wait 30"; echo "waitfor ingame"; echo "wait 200"; echo "ui off"
    # name x y bearing pitch dist
    while read -r name x y b p d; do
      echo "cam set $x $y $b $p $d"; echo "wait 420"
      # a: as shipped; b: weathering off; c: only fade, wash and film off; d: grade neutral; e: grade neutral, haze off;
      # f: grade neutral, haze off, weathering off (the content alone)
      echo "jshot ${yr}_${name}_a_shipped"
      echo "console wb.Set wx.off 1"; echo "wait 40"; echo "jshot ${yr}_${name}_b_wxoff"; echo "console wb.Set wx.off 0"
      echo "console wb.Set wx.gain_a 0 0 1 1"; echo "wait 40"; echo "jshot ${yr}_${name}_c_nofadefilm"; echo "console wb.Set wx.gain_a 1 1 1 1"
      echo "console wb.Set grade.saturation 1.0"; echo "console wb.Set grade.contrast 1.0"; echo "console wb.Set grade.temp 6500"
      echo "console wb.Set local.shadows 1.0"; echo "wait 40"
      echo "jshot ${yr}_${name}_d_gradeneutral"
      echo "console wb.Set air.high.top 0.0"; echo "console wb.Set air.high.add 0.0"; echo "wait 40"
      echo "jshot ${yr}_${name}_e_nohaze"
      echo "console wb.Set wx.off 1"; echo "wait 40"; echo "jshot ${yr}_${name}_f_content"; echo "console wb.Set wx.off 0"
      # back to as shipped for the next view
      echo "console wb.Set grade.saturation 0.80"; echo "console wb.Set grade.contrast 1.10"; echo "console wb.Set grade.temp 6900"
      echo "console wb.Set local.shadows 0.75"; echo "console wb.Set air.high.top 0.32"; echo "console wb.Set air.high.add 0.05"
    done <<VIEWS
town 1892 1876 45 40 900
street 1892 1876 45 40 300
county 2048 2048 45 45 2600
VIEWS
    echo "quit"
  } > "$f"
done
ls "$out"
