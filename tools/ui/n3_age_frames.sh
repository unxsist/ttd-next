#!/usr/bin/env bash
# step 2b ui-age: the review frames in docs/steps/frames/n3_age_*.jpg, cut from two capture runs (3440 x 1440, Top):
#   tools/ui/n3_age_frames.sh art/out/game/<run of n3_age_play.txt> [art/out/game/<run of n3_age_cards.txt>]
# Cards are cut at full size (one device pixel a pixel); whole screens are halved.
set -euo pipefail
play="${1:?the folder of the n3_age_play run}"; cards="${2:-}"
out="$(cd "$(dirname "$0")/../.." && pwd)/docs/steps/frames"
t="$(mktemp -d)"; trap 'rm -rf "$t"' EXIT
card() { magick "$1" -crop "480x${2}+2960+340" +repage "$t/$3.png"; }   # the context panel at the right edge
row() { local o="$1"; shift; local a=(); for n in "$@"; do a+=("$t/$n.png"); done; magick "${a[@]}" +append -quality 86 "$out/$o.jpg"; }
p="$play"
for n in pit_asleep pit_awake pit_served ironworks_working ironworks_lacks; do card "$p/n3a_card_$n.jpg" 760 "$n"; done
row n3_age_cards_works pit_asleep pit_awake pit_served ironworks_working ironworks_lacks
for n in town_2 town_grown town_city station_people; do card "$p/n3a_card_$n.jpg" 760 "$n"; done
row n3_age_cards_town town_2 town_grown town_city station_people
for n in train_coal train_burns train_crawl; do card "$p/n3a_card_$n.jpg" 760 "$n"; done
card "$p/n3a_list_crawl.jpg" 760 list_crawl
row n3_age_cards_fuel train_coal train_burns train_crawl list_crawl
card "$p/n3a_depot_buy.jpg" 800 depot
magick "$p/n3a_depot_buy_hover.jpg" -crop 860x800+2580+340 +repage "$t/depot_hover.png"
row n3_age_depot depot depot_hover
magick "$p/n3a_tree_start.jpg" "$p/n3a_tree_mid.jpg" "$p/n3a_tree_done.jpg" -crop 2440x1310+500+10 +repage -resize 50% -append -quality 84 "$out/n3_age_tree.jpg"
magick "$p/n3a_saves_late.jpg" -crop 2140x470+250+350 +repage -resize 60% "$t/s1.png"
magick "$p/n3a_saves_ask.jpg" -crop 2140x470+250+190 +repage -resize 60% "$t/s2.png"
magick "$t/s1.png" "$t/s2.png" -append -quality 86 "$out/n3_age_saves.jpg"
magick "$p/n3a_save_mark.jpg" -crop 420x240+3000+1190 +repage "$t/m1.png"
magick "$p/n3a_save_mark_done.jpg" -crop 420x240+3000+1190 +repage "$t/m2.png"
magick "$t/m1.png" "$t/m2.png" +append -quality 88 "$out/n3_age_save_mark.jpg"
magick "$p/n3a_chip_pit_asleep.jpg" -crop 1100x560+1150+320 +repage "$t/c1.png"
magick "$p/n3a_map_ironworks_lacks.jpg" -crop 1100x560+1150+320 +repage "$t/c2.png"
magick "$p/n3a_map_crawl.jpg" -crop 1100x560+1150+320 +repage "$t/c3.png"
magick "$t/c1.png" "$t/c2.png" "$t/c3.png" +append -quality 84 "$out/n3_age_map_marks.jpg"
magick "$p/n3a_map_towns.jpg" -resize 50% -quality 84 "$out/n3_age_map_towns.jpg"
if [[ -n "$cards" ]]; then
  for n in camp_nostation camp_served sawmill_noinput sawmill_working train; do card "$cards/n3c_card_$n.jpg" 760 "$n"; done
  row n3_age_cards_camp camp_nostation camp_served sawmill_noinput sawmill_working train
fi
ls -la "$out"/n3_age_*.jpg | awk '{print $5, $9}'
