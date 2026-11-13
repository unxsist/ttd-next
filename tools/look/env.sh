# The look engineer's own checkout, packaged build and capture folder on the build PC. Source it before
# any tools/buildpc/ue-*.sh call: source tools/look/env.sh
# The checkout shares the main checkout's generated content (materials, imported assets) through
# a directory junction, so the film always shows what the integrator has imported last.
export UE_BEAST_DIR=C:/dev/ttd-next-look
export UE_BUNDLE=ttd-next-look.bundle
export UE_GAME_DIR=C:/Games/WaybillLook
export UE_CAPTURE_DIR=C:/ttd/captures-look
export UE_SHARE_GENERATED=C:/dev/ttd-next
export UE_MANIFEST=C:/dev/ttd-next/game/Content/Data/assets.json
