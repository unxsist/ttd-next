#!/usr/bin/env bash
# Copies the review renders from art/out/village into docs/art/review/village as JPGs under 400 KB.
cd "$(dirname "$0")/../../../.."
src=art/out/village; dst=docs/art/review/village
mkdir -p $dst
put() { # in out
  [ -f "$1" ] || return
  for q in 86 82 78 72 66 60; do
    magick "$1" -resize '1600x1600>' -quality $q "$2"
    [ $(stat -c %s "$2") -lt 400000 ] && return
  done
}
for f in $src/*_far.jpg; do
  id=$(basename "$f" _far.jpg)
  case $id in family_*) continue;; esac
  put $src/${id}_far.jpg $dst/${id}_01_far.jpg
  put $src/${id}_near.jpg $dst/${id}_02_near.jpg
  put $src/${id}_macro.jpg $dst/${id}_03_macro.jpg
  [ -f $src/${id}_sheet.jpg ] && put $src/${id}_sheet.jpg $dst/${id}_04_sheet.jpg
  [ -f $src/${id}_sheet.png ] && [ ! -f $src/${id}_sheet.jpg ] && put $src/${id}_sheet.png $dst/${id}_04_sheet.jpg
done
i=1
for n in street_far street_west street_east street_near street_near2 mill_far mill_near; do
  put $src/family_$n.jpg $dst/family_0${i}_$n.jpg; i=$((i+1))
done
ls -la $dst | awk '$5>400000{print "TOO BIG", $9, $5}'
ls $dst | wc -l
