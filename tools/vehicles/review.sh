#!/usr/bin/env bash
# vehicles-engine: the review batch under one hand-held game slot: water (the canal_lock save, a canal dug at 4 s),
# the coast, trains followed, an aircraft followed. Captures render at a fixed step: they may share the game seat
# (UE_SLOT_SHARE=1); never use this for frame times. Frames land in game/Saved/cycles/<label>/.
#   tools/vehicles/review.sh <tag> [water] [coast] [trains] [air] [parade]   (none: the first four)   RES=3440x1440 by default
#   parade: the demo's made-up traffic on Marlvale with SHIPS=id,id,... (FOLLOW=ship:80 to follow one)
set -uo pipefail
cd "$(dirname "$0")/../.."
export UE_SLOT_SHARE=${UE_SLOT_SHARE:-1} UE_BEAST_DIR=C:/dev/ttd-next-sound UE_BUNDLE=ttd-next-sound.bundle UE_SLOT_LABEL=vehicles-engine TMPDIR=${TMPDIR:-$PWD/build/tmp}
tag="${1:?tag}"; shift
want="${*:-water coast trains air}"
res="${RES:-3440x1440}"
for f in water_shots trains_shots coast_shots canal_dig air_shots parade_shots; do scp -q tools/vehicles/$f.txt buildpc:C:/ttd/vehicles/$f.txt 2>/dev/null; done
S='C:\ttd\smoke\v04'
# the art manifest is not in git: take main's (the imports write it there), or this checkout draws yesterday's art
tools/buildpc/brun.sh 'Copy-Item C:\dev\ttd-next\game\Content\Data\assets.json C:\dev\ttd-next-sound\game\Content\Data\assets.json.new -Force; Move-Item C:\dev\ttd-next-sound\game\Content\Data\assets.json.new C:\dev\ttd-next-sound\game\Content\Data\assets.json -Force' >/dev/null 2>&1
for w in $want; do
  case "$w" in
    water)  tools/rail/run.sh ve_${tag}_water capture 50 --shots tools/vehicles/water_shots.txt --res $res -load=$S\\canal_lock.wbsave -buildscript=C:/ttd/vehicles/canal_dig.txt
            tools/rail/frames.sh ve_${tag}_water 4 10 15 22 30 38 ;;
    coast)  tools/rail/run.sh ve_${tag}_coast capture 30 --shots tools/vehicles/coast_shots.txt --res $res -load=$S\\coastal_ship.wbsave
            tools/rail/frames.sh ve_${tag}_coast 3 8 13 17 22 27 ;;
    trains) tools/rail/run.sh ve_${tag}_trains capture 45 --shots tools/vehicles/trains_shots.txt --res $res -load=$S\\bus_feeds_train.wbsave
            tools/rail/frames.sh ve_${tag}_trains 4 10 18 24 32 40 ;;
    parade) tools/rail/run.sh ve_${tag}_parade capture 40 --shots tools/vehicles/parade_shots.txt --res $res -map=marlvale -modesdemo -modesships=${SHIPS:-ship_motorbarge_1905_a,ship_narrowboat_1850_a,ship_barge_1850_a} ${FOLLOW:+-modesfollow=$FOLLOW}
            tools/rail/frames.sh ve_${tag}_parade 4 10 16 22 28 35 ;;
    takeoff) tools/rail/run.sh ve_${tag}_takeoff capture 115 --shots tools/vehicles/air_shots.txt --res $res -map=marlvale -modesdemo -modesships=ship_motorbarge_1905_a -modesair=${AIR:-aircraft_1966_jet_a,aircraft_1934_twin_a} -modesaircircuit=small -modesfollow=air:${DIST:-120}
            tools/rail/frames.sh ve_${tag}_takeoff --sheet 6x4 10 20 30 40 50 60
            tools/rail/frames.sh ve_${tag}_takeoff 70 80 90 100 108 112 ;;
    air)    tools/rail/run.sh ve_${tag}_air capture 50 --shots tools/vehicles/air_shots.txt --res $res -load=$S\\two_airports.wbsave -modesfollow=air:250
            tools/rail/frames.sh ve_${tag}_air 5 12 20 28 36 45 ;;
  esac
done
echo "REVIEW DONE $tag"
