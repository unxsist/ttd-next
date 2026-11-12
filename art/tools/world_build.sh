#!/usr/bin/env bash
# Rebuilds the whole world texture library on the build PC (C:\ttd\textures\world) and brings the index back into the repo.
#   art/tools/world_build.sh [--force] [name ...]
set -eu
cd "$(dirname "$0")/../.."
python3 art/tools/world_lib.py sync >/dev/null
tools/buildpc/bl.sh world art/tools/world_textures.py "$@" 2>&1 | grep -E "^built|^index|^sheet|Error|error|Traceback|File |blender exit"
python3 art/tools/world_lib.py sync
