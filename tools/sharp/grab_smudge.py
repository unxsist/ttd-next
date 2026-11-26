#!/usr/bin/env python3
"""s3b-sharp: counts purple-red pixels (rejected history of the wagons' red underframes smudged onto the ground, never
in the land or the logs: red well above green and blue near green) in each frame of a grab, moving and standing.
Usage: python grab_smudge.py DIR [DIR...]   prints per grab: frames with a smudge, the worst frame's pixel count."""
import os, sys
import numpy as np
from PIL import Image
for d in sys.argv[1:]:
    n = os.path.basename(os.path.normpath(d))
    still = {l.split(',')[0]: l.split(',')[5] for l in open(os.path.join(d, 'measure.csv')) if l[0].isdigit()}
    hit, worst, mv = 0, (0, ''), 0
    for i, s in sorted(still.items(), key=lambda kv: int(kv[0])):
        if s == '1': continue
        mv += 1
        a = np.asarray(Image.open(os.path.join(d, f'{n}_{int(i):04d}.png')).convert('RGB'), dtype=np.int32)
        R, G, B = a[..., 0], a[..., 1], a[..., 2]
        m = (R > G + 35) & (B > G - 8) & (R > 70)
        c = int(m.sum())
        if c >= 12: hit += 1
        if c > worst[0]: worst = (c, i)
    print(f"{n}: {hit} of {mv} moving frames with a smudge (12+ px); worst frame {worst[1]}: {worst[0]} px")
