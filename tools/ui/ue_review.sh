#!/bin/bash
# Builds the review images of the engine interface in docs/review/ue-ui/ (JPG, under 500 KB each) from the
# captures in art/out/ui/ue/ (game: tools/ui/ue_run.sh; prototype: tools/ui/shot.sh with &bg=808080), and
# prints the comparison numbers. Run after: spike6, sizes (three resolutions), world and live.
set -u
cd "$(dirname "$0")/../.."
O=art/out/ui/ue; D=docs/review/ue-ui; mkdir -p $D $O/proto
jpg() { magick "$1" -sampling-factor 4:2:0 -define jpeg:extent=${3:-300KB} "$2"; }
pair() { # name, game png, prototype png, crop
  magick \( "$3" -crop "$4" +repage \) \( "$2" -crop "$4" +repage \) -background '#202020' -splice 6x0+0+0 +append -chop 6x0+0+0 $O/_t.png && jpg $O/_t.png $D/$1.jpg
}
G=$O/spike6; P=$O/proto
pair vehicle_tabs_side $G/vehicle_tabs_dark.png $P/vehicle_tabs_dark.png 790x1010+1770+50
magick \( $P/vehicle_tabs_dark.png -crop 790x1010+1770+50 +repage \) \( $G/vehicle_tabs_dark.png -crop 790x1010+1770+50 +repage \) -compose difference -composite -evaluate multiply 4 $O/_t.png && jpg $O/_t.png $D/vehicle_tabs_diff.jpg
pair vehicle_tabs_light_side $G/vehicle_tabs_light.png $P/vehicle_tabs_light.png 790x1010+1770+50
pair hud_side $G/hud_dark.png $P/hud_dark.png 1000x300+0+0
pair hud_bottom_side $G/hud_dark.png $P/hud_dark.png 900x130+830+1310
pair hud_right_side $G/hud_dark.png $P/hud_dark.png 420x700+2140+0
pair why_side $G/why_dark.png $P/why_dark.png 700x540+900+680
pair tooltip_side $G/hud_tooltip_dark.png $P/hud_tooltip_dark.png 520x200+820+1240
pair snack_side $G/hud_build_dark.png $P/hud_build_dark.png 520x110+1020+1290
magick \( $P/vehicle_tabs_dark.png -crop 380x26+1784+348 +repage \) \( $G/vehicle_tabs_dark.png -crop 380x26+1784+348 +repage \) \( $P/vehicle_tabs_dark.png -crop 380x40+1784+300 +repage \) \( $G/vehicle_tabs_dark.png -crop 380x40+1784+300 +repage \) -append -filter point -resize 400% $O/_t.png && jpg $O/_t.png $D/text_zoom.jpg
[ -f $G/scroll_dark.png ] && magick $G/scroll_dark.png -crop 500x260+0+36 +repage $O/_t.png && jpg $O/_t.png $D/scroll.jpg
[ -f $G/catalogue_dark.png ] && magick $G/catalogue_dark.png -crop 800x330+880+110 +repage $O/_t.png && jpg $O/_t.png $D/catalogue.jpg
[ -f $G/finances_dark.png ] && magick $G/finances_dark.png -crop 680x400+940+90 +repage $O/_t.png && jpg $O/_t.png $D/finances.jpg
[ -f $G/calib.png ] && magick $G/calib.png -crop 1500x760+0+0 +repage -resize 66% $O/_t.png && jpg $O/_t.png $D/calibration.jpg
# sizes: the same windows at true pixels, top left of each capture
[ -f $O/size1080/size_100.png ] && pair sizes_1080p $O/size1080/size_100.png $P/res_1080p.png 1070x480+40+40
[ -f $O/size4k/size_100.png ] && pair sizes_4k $O/size4k/size_100.png $P/res_4k.png 1200x760+80+80
[ -f $O/size1440/size_75.png ] && pair sizes_75 $O/size1440/size_75.png $P/scale_75.png 960x420+40+40
[ -f $O/size1440/size_150.png ] && pair sizes_150 $O/size1440/size_150.png $P/scale_150.png 1200x760+80+80
[ -f $O/world/world_default.png ] && magick $O/world/world_default.png -resize 1920x $O/_t.png && jpg $O/_t.png $D/world_default.jpg 400KB
[ -f $O/live/live_six.png ] && magick $O/live/live_six.png -resize 1920x $O/_t.png && jpg $O/_t.png $D/live_six.jpg 400KB
[ -f $O/live/live_default_full.png ] && magick \( $O/live/live_default_full.png -crop 378x177+2173+411 +repage \) \( $O/live/live_default.png -crop 378x177+2173+411 +repage \) \( $O/live/live_default_lighter.png -crop 378x177+2173+411 +repage \) -background '#202020' -splice 6x0+0+0 +append -chop 6x0+0+0 $O/_t.png && jpg $O/_t.png $D/live_modes.jpg
[ -f $O/behaviour/behaviour_focus.png ] && magick $O/behaviour/behaviour_focus.png -crop 420x520+280+480 +repage $O/_t.png && jpg $O/_t.png $D/focus_ring.jpg
[ -f $O/behaviour/behaviour_hover_tip.png ] && magick $O/behaviour/behaviour_hover_tip.png -crop 640x230+900+1210 +repage $O/_t.png && jpg $O/_t.png $D/hover_tooltip.jpg
rm -f $O/_t.png
python3 tools/ui/ue_compare.py $G/vehicle_tabs_dark.png $P/vehicle_tabs_dark.png $O/cmp e3_orders=1770,50,400,469 g7_cargo=2162,50,398,532 e4_history=1770,550,400,507 liveview=0,964,282,198 topbar=0,0,2560,40 toolbar=964,1374,632,66 minimap=0,1194,254,246
ls -la $D | awk '{print $5, $9}' | column -t
