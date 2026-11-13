#!/usr/bin/env bash
# The level of a take's soundtrack every three seconds, against the shots: a check by numbers that
# every cue landed (nobody on this machine can listen).   tools/look/sound_check.sh <take label>
set -euo pipefail
cd "$(dirname "$0")/../.."
source tools/look/env.sh
label="${1:?take label}"; tmp=$(mktemp --suffix=.wav)
tools/buildpc/brun.sh "& ffmpeg -y -loglevel error -i '$UE_CAPTURE_DIR/$label/waybill_showcase_sound.mp4' -vn -ac 1 -ar 16000 -c:a pcm_s16le '$UE_CAPTURE_DIR/$label/mix_check.wav'" >/dev/null
scp -q "buildpc:$UE_CAPTURE_DIR/$label/mix_check.wav" "$tmp"
python3 - "$tmp" game/Content/Data/shots/film.txt <<'PY'
import math, struct, sys, wave
w = wave.open(sys.argv[1]); sr = w.getframerate(); n = w.getnframes()
data = struct.unpack("<%dh" % n, w.readframes(n))
shots, t = [], 0.0
for line in open(sys.argv[2]):
    tok = line.split("#")[0].split()
    if len(tok) >= 2 and tok[0] == "shot":
        d = next((float(k[4:]) for k in tok[2:] if k.startswith("dur=")), 5.0)
        shots.append((tok[1], t)); t += d
for sec in range(0, n // sr, 3):
    seg = data[sec * sr:(sec + 3) * sr]
    db = 20 * math.log10(max(math.sqrt(sum(x * x for x in seg) / max(len(seg), 1)) / 32768, 1e-6))
    name = [s for s, t0 in shots if t0 <= sec][-1]
    print(f"{sec:4d}s {db:6.1f} dB {'#' * max(0, int((db + 60) / 1.5))} {name}")
PY
rm -f "$tmp"
