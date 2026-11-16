#!/usr/bin/env bash
# The brand checkout on the build PC (logo, emblem, build-card pictures). Source before tools/buildpc/ue-*.sh.
# ttd-next-sound: its Generated is a junction to main's content, so its games show main's art.
export UE_BEAST_DIR=C:/dev/ttd-next-sound UE_BUNDLE=ttd-next-brand.bundle UE_CAPTURE_DIR=C:/ttd/captures-brand
export UE_SLOT_LABEL="${UE_SLOT_LABEL:-brand}" UE_GAME_DIR="${UE_GAME_DIR:-C:/Games/WaybillBrand}"
export TMPDIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)/build/tmp"
