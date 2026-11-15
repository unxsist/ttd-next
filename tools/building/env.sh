#!/usr/bin/env bash
# build-lead's checkout on the build PC (the building tools). Source before tools/buildpc/ue-*.sh or tools/building/run.sh.
export UE_BEAST_DIR=C:/dev/ttd-next-rail UE_BUNDLE=ttd-next-rail.bundle UE_CAPTURE_DIR=C:/ttd/captures-build
export UE_GAME_DIR="${UE_GAME_DIR:-C:/Games/WaybillBuild}" UE_SLOT_LABEL="${UE_SLOT_LABEL:-build-lead}"
export UE_MANIFEST="${UE_MANIFEST:-C:/dev/ttd-next-rail/game/Content/Data/assets.json}"
