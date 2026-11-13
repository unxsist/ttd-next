#!/usr/bin/env bash
# The interface engineer's own checkout and build on the build PC. Source it before any tools/buildpc/ue-*.sh call:
#   source tools/ui/ue-env.sh
# Content/Generated (imported meshes and materials) is shared with the main checkout through a junction,
# so the world behind the interface is the one the world engineer last built.
export UE_BEAST_DIR=C:/dev/ttd-next-ui UE_BUNDLE=ttd-next-ui.bundle UE_GAME_DIR=C:/Games/WaybillUi UE_CAPTURE_DIR=C:/ttd/captures-ui
export UE_SHARE_GENERATED=C:/dev/ttd-next
# ue-common.sh reads UE_MANIFEST under "set -u"; the interface never imports assets, so this is only read.
export UE_MANIFEST=C:/dev/ttd-next/game/Content/Data/assets.json
