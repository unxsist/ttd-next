#!/bin/bash
# small machine: copies chosen review renders from art/out/aircraft into docs/art/review/aircraft as JPGs under 400 KB.
#   art/blender/aircraft/review_images.sh <src.jpg> <name> [<src.jpg> <name> ...]
set -e
cd "$(dirname "$0")/../../.."
mkdir -p docs/art/review/aircraft
while [ $# -ge 2 ]; do
  magick "art/out/aircraft/$1" -resize 1600x900\> -quality 82 -define jpeg:extent=390kb "docs/art/review/aircraft/$2.jpg"
  echo "docs/art/review/aircraft/$2.jpg $(stat -c %s docs/art/review/aircraft/$2.jpg) bytes"
  shift 2
done
