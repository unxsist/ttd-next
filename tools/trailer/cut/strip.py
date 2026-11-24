#!/usr/bin/env python3
"""A strip of frames at 10 a second with their clip times, to time events in a clip (tr-cut). Runs on the build PC.

    python strip.py <clip id> <from s> <seconds> [crop w:h:x:y] [cols]    -> look/s_<id>_<from>.jpg
"""
import os
import subprocess
import sys

cid, a, d = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
crop = sys.argv[4] if len(sys.argv) > 4 and sys.argv[4] != "-" else None
cols = int(sys.argv[5]) if len(sys.argv) > 5 else 5
n = int(round(d * 10))
rows = (n + cols - 1) // cols
os.makedirs("look", exist_ok=True)
vf = ["fps=10"] + ([f"crop={crop}"] if crop else []) + ["scale=480:-2",
      f"drawtext=fontfile=fonts/ArchivoTicket-Medium.ttf:text='%{{eif\\:t+{a}\\:d}}.%{{eif\\:mod((t+{a})*10+0.5\\,10)\\:d}}':"
      "x=4:y=4:fontsize=24:fontcolor=white:box=1:boxcolor=black@0.6", f"tile={cols}x{rows}"]
out = f"look/s_{cid}_{a:g}.jpg"
subprocess.run(["ffmpeg", "-v", "error", "-y", "-ss", str(a), "-t", str(d), "-i", rf"C:\ttd\trailer\clips\{cid}.mp4",
                "-vf", ",".join(vf), "-frames:v", "1", "-q:v", "4", out], check=True)
print(out)
