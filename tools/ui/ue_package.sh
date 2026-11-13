#!/usr/bin/env bash
# Builds and packages the interface checkout on the build PC (tools/buildpc/ue-package.sh with the interface's
# environment), keeping its compilers and the cook at normal priority meanwhile.
here="$(cd "$(dirname "$0")" && pwd)"
source "$here/ue-env.sh"
"$here/ue_prio.sh" >/dev/null 2>&1 &
"$here/../buildpc/ue-package.sh" "$@"
