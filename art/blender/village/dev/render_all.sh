#!/usr/bin/env bash
# Review renders one asset per Blender process, with retries: the build PC's GPU is shared, and a failed HIP launch kills the
# whole process. The third try renders on the CPU.
#   art/blender/village/dev/render_all.sh [shots] [id ...]
cd "$(dirname "$0")/../../../.."
shots="${1:-far,near}"; shift || true
ids="$*"
[ -z "$ids" ] && ids=$(python3 - <<'PY'
import re
src = open("art/blender/village/registry.py").read() + open("art/blender/village/house.py").read()
ids = re.findall(r'ASSETS\["([a-z0-9_]+)"\]', src) + re.findall(r'^    "(house_[a-z_]+)": dict', src, re.M)
seen = []
[seen.append(i) for i in ids if i not in seen]
print(" ".join(seen))
PY
)
for id in $ids; do
  first=${shots%%,*}
  for try in 1 2 3; do
    stamp=$(mktemp)
    extra=""; [ $try = 3 ] && extra="--cpu"
    BL_TIMEOUT=420 tools/buildpc/bl.sh village art/blender/village/build_all.py --only=$id --noexport --shots=$shots --samples=48 $extra > /tmp/village_render_$id.log 2>&1
    last=${shots##*,}
    if [ art/out/village/${id}_${last}.jpg -nt $stamp ]; then echo "$(date +%T) ok $id (try $try)"; rm -f $stamp; break; fi
    echo "$(date +%T) FAILED $id (try $try)"; rm -f $stamp
  done
done
echo "$(date +%T) renders done"
