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
    seaships) tools/rail/run.sh ve_${tag}_seaships capture 75 --shots tools/vehicles/air_shots.txt --res $res -map=sallowwold -modesdemo -modesships=ship_packet_1850_a,ship_collier_1860_a,ship_steamer_1895_a,ship_coaster_1935_a,ship_coaster_1935_a_timber,ship_coaster_1935_tank_a,ship_bulk_1960_a,ship_bulk_1960_tank_a,ship_ferry_1965_a,ship_container_1975_a,ship_pushconvoy_2025_a,ship_cargo_2040_a -modesfollow=shipcycle:140
            tools/rail/frames.sh ve_${tag}_seaships 4 10 16 22 28 34; tools/rail/frames.sh ve_${tag}_seaships 40 46 52 58 64 70 ;;
    riverships) tools/rail/run.sh ve_${tag}_riverships capture 63 --shots tools/vehicles/air_shots.txt --res $res -map=marlvale -modesdemo -modesships=ship_barge_1850_a,ship_narrowboat_1850_a,ship_launch_1880_a,ship_motorbarge_1905_a,ship_motorbarge_1905_tank_a,ship_motorbarge_1965_a,ship_motorbarge_1965_tank_a,ship_hydrofoil_1965_a,ship_containerbarge_1990_a,ship_waterbus_1998_a -modesfollow=shipcycle:90
            tools/rail/frames.sh ve_${tag}_riverships 4 10 16 22 28 34; tools/rail/frames.sh ve_${tag}_riverships 40 46 52 58 ;;
    allair) tools/rail/run.sh ve_${tag}_allair capture 99 --shots tools/vehicles/air_shots.txt --res $res -map=marlvale -modesdemo -modesships=ship_launch_1880_a -modesair=aircraft_1922_biplane_a,aircraft_1928_trimotor_a,aircraft_1932_large_a,aircraft_1933_feeder_a,aircraft_1934_twin_a,aircraft_1947_propliner_a,aircraft_1953_turboprop_a,aircraft_1958_quadjet_a,aircraft_1962_commuter_a,aircraft_1966_jet_a,aircraft_1971_jumbo_a,aircraft_1989_narrowbody_a,aircraft_1994_widebody_a,aircraft_1996_regional_a,aircraft_2038_ecommuter_a,aircraft_2042_clean_a -modesaircircuit=small -modesfollow=aircycle:110
            tools/rail/frames.sh ve_${tag}_allair 4 10 16 22 28 34; tools/rail/frames.sh ve_${tag}_allair 40 46 52 58 64 70; tools/rail/frames.sh ve_${tag}_allair 76 82 88 94 ;;
    stock1|stock2|stock3|stock4|stock5)
            case "$w" in
              stock1) ex=loco_single_1850_a,tender_1850_a,coach_4w_1850_a,coach_4w_1850_a,coach_4w_1850_a,coach_brake_4w_1850_a; fr=loco_goods_1880_a,tender_early_a,wagon_coal_a,wagon_coal_a,wagon_coal_a,wagon_coal_a,wagon_van_a,wagon_brake_a ;;
              stock2) ex=loco_mixed_1906_a,tender_large_a,coach_a,coach_a,coach_a,coach_mail_1935_a,coach_brake_a; fr=loco_heavy_1911_a,tender_late_a,wagon_ore_a,wagon_timber_a,wagon_steel_a,wagon_plank_a,wagon_grain_a,wagon_tank_a,wagon_brake_a ;;
              stock3) ex=loco_express_1922_a,tender_large_b,coach_1935_a,coach_1935_a,coach_1935_a; fr=loco_diesel_1976_heavy_a,wagon_hopper_1970_a,wagon_container_1970_a,wagon_tank_1970_a,wagon_grain_1970_a,wagon_ore_1970_a,wagon_steel_1970_a,wagon_timber_1970_a ;;
              stock4) ex=hst_1995_a_power,hst_1995_a_trailer,hst_1995_a_trailer,hst_1995_a_trailer,hst_1995_a_power_rear; fr=loco_diesel_1959_bobo_a,coach_1970_a,coach_1970_a,coach_1970_a ;;
              stock5) ex=emu_2040_a_cab,emu_2040_a_mid,emu_2040_a_mid,emu_2040_a_cab_rear; fr=loco_electric_2000_a,coach_1995_a,coach_1995_a,coach_1995_a ;;
            esac
            tools/rail/run.sh ve_${tag}_$w capture 30 --shots tools/vehicles/stock_shots.txt --res $res -rail=test -railgoods -railexpress=$ex -railfreight=$fr
            tools/rail/frames.sh ve_${tag}_$w 3 7 11 17 22 27 ;;
    crash)  tools/rail/run.sh ve_${tag}_crash capture 25 --shots tools/vehicles/crash_shots.txt --res $res -load=C:/ttd/film/crash_scene.wbsave
            tools/rail/frames.sh ve_${tag}_crash 6 9 11 13 17 23 ;;
    air)    tools/rail/run.sh ve_${tag}_air capture 50 --shots tools/vehicles/air_shots.txt --res $res -load=$S\\two_airports.wbsave -modesfollow=air:250
            tools/rail/frames.sh ve_${tag}_air 5 12 20 28 36 45 ;;
  esac
done
echo "REVIEW DONE $tag"
