#!/usr/bin/env bash
# A before/after pair for the water work (the working notes): two game frames side by side, labelled, small.
#   tools/water/pair.sh <before.jpg> <after.jpg> <out.jpg> [before label] [after label]
set -euo pipefail
b="$1"; a="$2"; out="$3"; lb="${4:-before}"; la="${5:-after}"
magick \( "$b" -resize 960x -gravity northwest -fill white -undercolor '#000000a0' -pointsize 26 -annotate +12+10 " $lb " \) \
       \( "$a" -resize 960x -gravity northwest -fill white -undercolor '#000000a0' -pointsize 26 -annotate +12+10 " $la " \) \
       +append -strip -quality 80 "$out"
ls -la "$out"
