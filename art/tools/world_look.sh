#!/usr/bin/env bash
# Builds the named textures and stacks their check strips into one image to look at: art/out/world/look.jpg
#   art/tools/world_look.sh NAME ...
set -u
cd "$(dirname "$0")/../.."
art/tools/world_check.sh "$@" | cut -c1-340
args=()
for n in "$@"; do case "$n" in --*) ;; *) [ -f art/out/world/${n}_check.jpg ] && args+=( "(" art/out/world/${n}_check.jpg -resize 1800x ")" );; esac; done
[ ${#args[@]} -gt 0 ] && magick "${args[@]}" -append -quality 86 art/out/world/look.jpg
