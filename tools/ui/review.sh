#!/bin/bash
# Capture every prototype screen at 2560 x 1440 in both themes into docs/ui/review/ as JPG under 500 KB.
#   tools/ui/review.sh            everything
#   tools/ui/review.sh hud line   only the screens whose name contains one of the words
# Needs chromium and ImageMagick. PNG captures go to art/out/ui/review/ (not in git).
set -u
cd "$(dirname "$0")/../.."
out=docs/ui/review; tmp=art/out/ui/review; mkdir -p $out $tmp
# name | query | optional size "W H"
SCREENS=(
  "hud|open=lines,vehicle:e3,liveview:g7&show=news&tool=track"
  "hud_build|show=snack&open=liveview:g7"
  "hud_tooltip|show=tip&open=liveview:g7"
  "vehicle_tabs|open=vehicle:e3:orders:pin:1780:60,vehicle:g7:cargo:pin:2172:60,vehicle:e4:history:pin:1780:560,liveview:g7"
  "lines_editor|open=lines,line:valley"
  "station_town_industry|open=station:hollowbrook,town:hollowbrook,industry:mill"
  "why|open=station:hollowbrook&show=why"
  "catalogue_1905|open=catalogue"
  "catalogue_2040|era=2040&open=catalogue"
  "hud_2040|era=2040&open=lines,vehicle:e3&show=news&tool=track"
  "finances|open=finances"
  "gazette_1905|open=gazette"
  "gazette_1960|era=1960&open=gazette"
  "gazette_2040|era=2040&open=gazette"
  "diagram|screen=diagram"
  "menu_main|screen=menu"
  "menu_newgame|screen=newgame"
  "menu_settings|screen=settings"
  "menu_pause|screen=pause"
  "res_1080p|open=lines,vehicle:e3&tool=track&vw=1920&vh=1080|1920 1080"
  "res_ultrawide|open=lines,vehicle:e3&tool=track&vw=3440&vh=1440|3440 1440"
  "res_4k|open=lines,vehicle:e3&tool=track&vw=3840&vh=2160|3840 2160"
  "scale_75|open=lines,vehicle:e3&tool=track&scale=75"
  "scale_150|open=lines,vehicle:e3&tool=track&scale=150"
)
# The kit page (every component in every state, every icon) is taller than a screen: one long capture per theme.
if [ $# -eq 0 ] || [[ " $* " == *" kit "* ]]; then
  python3 tools/ui/kit_states.py > /dev/null
  for theme in dark light; do
    chromium --headless --hide-scrollbars --force-device-scale-factor=1 --window-size=2560,2120 --virtual-time-budget=3000 \
      --screenshot=$tmp/kit_$theme.png "file://$PWD/ui/prototype/kit.html?theme=$theme" 2>/dev/null
    magick $tmp/kit_$theme.png -sampling-factor 4:2:0 -define jpeg:extent=480KB $out/kit_$theme.jpg
    echo "kit_$theme $(( $(stat -c%s $out/kit_$theme.jpg) / 1024 )) KB"
  done
fi
for entry in "${SCREENS[@]}"; do
  IFS='|' read -r name query size <<< "$entry"
  if [ $# -gt 0 ]; then hit=0; for w in "$@"; do [[ $name == *$w* ]] && hit=1; done; [ $hit = 1 ] || continue; fi
  for theme in dark light; do
    case $name in res_*|scale_*) [ $theme = light ] && continue;; esac
    f=${name}_${theme}
    tools/ui/shot.sh $tmp/$f.png "theme=$theme&$query" ${size:-2560 1440}
    crop=""; [ "$name" = res_4k ] && crop="-crop 2560x1440+0+0 +repage"     # 4K: the top left 2560 x 1440 at true pixels
    magick $tmp/$f.png $crop -sampling-factor 4:2:0 -define jpeg:extent=480KB $out/$f.jpg
    [ "$name" = hud ] && cp $out/$f.jpg $out/hud_${theme}_01.jpg      # the two images the player was promised first
    echo "$f $(( $(stat -c%s $out/$f.jpg) / 1024 )) KB"
  done
done
