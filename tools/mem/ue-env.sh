#!/usr/bin/env bash
# Engine B's (big maps and memory) checkout and package on the build PC. Source it before any tools/buildpc/ue-*.sh call:
#   source tools/mem/ue-env.sh
# Content/Generated is this checkout's own copy of main's (robocopy, 15 November), so the ground's materials can be
# rebuilt here (tools/ground/materials.sh) without touching main's. Refresh it from main's when main imports new art.
export UE_BEAST_DIR=C:/dev/ttd-next-ground UE_BUNDLE=ttd-next-ground.bundle UE_GAME_DIR=C:/Games/WaybillMem UE_CAPTURE_DIR=C:/ttd/captures-mem
export UE_MANIFEST=C:/dev/ttd-next/game/Content/Data/assets.json
export UE_SLOT_LABEL=engine-b
