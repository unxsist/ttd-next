#!/usr/bin/env bash
# tr-footage: runs wb_headless on the build PC with a stage script from tools/trailer/stage/ (core-run.sh ships only core/).
#   tools/trailer/core.sh <script> [--pull path]... [headless args...]
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
script="${1:?script}"; shift
ws="C:/ttd/ws/core-tr-footage"
ssh buildpc "if not exist ${ws//\//\\}\\tools\\trailer\\stage mkdir ${ws//\//\\}\\tools\\trailer\\stage" >/dev/null 2>&1 || true
scp -q "$script" "buildpc:$ws/$script"
pulls=(); while [[ "${1:-}" == --pull ]]; do pulls+=(--pull "$2"); shift 2; done
exec tools/buildpc/core-run.sh --label tr-footage "${pulls[@]}" headless --script "$script" "$@"
