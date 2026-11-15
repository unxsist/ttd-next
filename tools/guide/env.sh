#!/usr/bin/env bash
# guide's own the build PC checkout (C:\dev\ttd-next-guide), sharing main's generated content. Source before tools/buildpc/ue-*.sh.
export UE_BEAST_DIR=C:/dev/ttd-next-guide UE_BUNDLE=ttd-next-guide.bundle UE_GAME_DIR=C:/Games/WaybillGuide UE_CAPTURE_DIR=C:/ttd/captures-guide
export UE_SHARE_GENERATED=C:/dev/ttd-next UE_MANIFEST=C:/dev/ttd-next/game/Content/Data/assets.json UE_SLOT_LABEL=guide
export TMPDIR="${TMPDIR:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)/build/tmp}"
