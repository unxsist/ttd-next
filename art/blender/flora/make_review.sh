#!/usr/bin/env bash
# Builds docs/art/review/flora/ from the renders in art/out/flora (review/ from build_all.py --render=1, family_<tag>_* from
# family.py): JPGs of 1280 px under 400 KB, pairs side by side where one image per asset is enough.
#   art/blender/flora/make_review.sh [family tag, default v4]
cd "$(dirname "$0")/../../.."
tag="${1:-v4}"
src=art/out/flora; rev=$src/review; dst=docs/art/review/flora
mkdir -p $dst
one() {   # one <source> <dest name>
  [[ -f "$1" ]] || { echo "missing $1"; return; }
  for q in 74 68 60; do magick "$1" -resize 1280x -quality $q "$dst/$2.jpg"; [[ $(stat -c %s "$dst/$2.jpg") -lt 400000 ]] && break; done
}
pair() {  # pair <left> <right> <dest name>
  [[ -f "$1" && -f "$2" ]] || { echo "missing $1 or $2"; return; }
  for q in 74 68 60; do magick "$1" "$2" +append -resize 1280x -quality $q "$dst/$3.jpg"; [[ $(stat -c %s "$dst/$3.jpg") -lt 400000 ]] && break; done
}
if [[ "$1" == "stones" ]]; then   # make_review.sh stones [scene tag]: only the stones' images
  t="${2:-v3}"; st=$src/rocks
  one $st/scene_${t}_river_far.jpg stones_01_river_far
  one $st/scene_${t}_river_mid.jpg stones_02_river_mid
  one $st/scene_${t}_river_near.jpg stones_03_river_near
  one $st/scene_${t}_river_macro.jpg stones_04_river_macro
  one $st/scene_${t}_big_near.jpg stones_05_big_near
  one $st/scene_${t}_bank_near.jpg stones_06_bank_near
  one $st/scene_${t}_bank_macro.jpg stones_07_bank_macro
  u="${3:-}"   # make_review.sh stones <first tag> <second-pass tag>: the frames of the second pass replace and add
  if [[ -n "$u" ]]; then
    for pair in river_far:01 river_mid:02 river_near:03 river_macro:04 big_near:05 bank_near:06 bank_macro:07; do
      [[ -f $st/scene_${u}_${pair%%:*}.jpg ]] && one $st/scene_${u}_${pair%%:*}.jpg stones_${pair##*:}_${pair%%:*}
    done
    one $st/scene_${u}_a2_macro.jpg stones_08_a2_macro
    one $st/scene_${u}_reeds_macro.jpg stones_09_reeds_macro
    one $st/scene_${u}_reeds_near.jpg stones_10_reeds_near
    one $st/scene_${u}_collar_close.jpg stones_11_collar_close
    one $st/scene_${u}_fresh_macro.jpg stones_12_fresh_macro
    one $st/scene_${u}_outcrop_macro.jpg stones_13_outcrop_macro
    t="$u"
  fi
  # the first set's stones in the engine (left) and these in my review river (right), at about the same distance
  # (the engine frame as it was at commit c067a5b, 2026-11-13 about 19:30: the frame in the working tree was re-shot after the map work cleared the pool)
  git show c067a5b:docs/review/ue-rail/sitefit/08_weir_mid_after.jpg > /tmp/_fl_s0.jpg
  magick /tmp/_fl_s0.jpg -resize 1600x900! -crop 560x315+850+585 +repage -resize 640x360! /tmp/_fl_s1.jpg \
    && magick $st/scene_${t}_river_mid.jpg -resize 640x360! /tmp/_fl_s2.jpg \
    && magick /tmp/_fl_s1.jpg /tmp/_fl_s2.jpg +append -quality 84 $dst/stones_00_before_after.jpg
  echo "$(ls $dst/stones_*.jpg | wc -l) stone images"
  exit 0
fi
one $src/family_${tag}_wide.jpg family_01_wide
one $src/family_${tag}_far_a.jpg family_02_far_oak
one $src/family_${tag}_far_b.jpg family_03_far_spruce
one $src/family_${tag}_far_c.jpg family_04_far_willow
one $src/family_${tag}_near.jpg family_05_near_gate
one $src/family_${tag}_bare_wide.jpg family_06_bare_wide
one $src/family_${tag}_bare_far_a.jpg family_07_bare_far_oak
one $src/family_${tag}_bare_near.jpg family_08_bare_near_gate
magick art/out/nature/family_far.jpg -resize 640x360! /tmp/_fl_c1.jpg && magick $src/family_${tag}_wide.jpg -resize 640x360! /tmp/_fl_c2.jpg \
  && magick /tmp/_fl_c1.jpg /tmp/_fl_c2.jpg +append -quality 84 $dst/compare_first_set.jpg && rm -f /tmp/_fl_c1.jpg /tmp/_fl_c2.jpg
for t in oak willow poplar spruce pine lime birch beech apple; do
  one $rev/tree_${t}_a_01_far.jpg tree_${t}_a_01_far
  one $rev/tree_${t}_a_02_near.jpg tree_${t}_a_02_near
  [[ -f $rev/tree_${t}_a_09_bare.jpg ]] && one $rev/tree_${t}_a_09_bare.jpg tree_${t}_a_09_bare
  for l in b c; do [[ -f $rev/tree_${t}_${l}_01_far.jpg ]] && pair $rev/tree_${t}_${l}_01_far.jpg $rev/tree_${t}_${l}_02_near.jpg tree_${t}_${l}_far_near; done
done
one $rev/tree_oak_a_03_macro.jpg tree_oak_a_03_macro
one $rev/hedge_8m_a_01_near.jpg hedge_8m_a_01_near
one $rev/hedge_8m_a_09_bare.jpg hedge_8m_a_09_bare
pair $rev/hedge_8m_b_01_far.jpg $rev/hedge_8m_b_02_near.jpg hedge_8m_b_far_near
one $rev/hedge_gap_8m_01_near.jpg hedge_gap_8m_01_near
one $rev/hedge_gap_8m_02_macro.jpg hedge_gap_8m_02_macro
one $rev/hedge_gap_8m_09_bare.jpg hedge_gap_8m_09_bare
for b in bush_a bush_b bush_c; do pair $rev/${b}_01_near.jpg $rev/${b}_09_bare.jpg ${b}_near_bare; done
for g in grass_tuft_a grass_tuft_b flowers_patch_a flowers_patch_b reeds_clump_a lily_pads_a; do pair $rev/${g}_01_near.jpg $rev/${g}_02_macro.jpg ${g}_near_macro; done
echo "$(ls $dst/*.jpg | wc -l) images, $(du -sh $dst | cut -f1), largest $(ls -S $dst/*.jpg | head -1 | xargs stat -c '%n %s')"
