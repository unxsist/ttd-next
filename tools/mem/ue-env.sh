#!/usr/bin/env bash
# Engine B's (big maps and memory) checkout and package on the build PC. Source it before any tools/buildpc/ue-*.sh call:
#   source tools/mem/ue-env.sh
# Content/Generated is a junction to main's (C:\dev\ttd-next), so the world is the one the integrator last imported;
# nothing here builds materials or imports (that would write main's content).
export UE_BEAST_DIR=C:/dev/ttd-next-ground UE_BUNDLE=ttd-next-ground.bundle UE_GAME_DIR=C:/Games/WaybillMem UE_CAPTURE_DIR=C:/ttd/captures-mem
export UE_SHARE_GENERATED=C:/dev/ttd-next
export UE_MANIFEST=C:/dev/ttd-next/game/Content/Data/assets.json
export UE_SLOT_LABEL=engine-b
