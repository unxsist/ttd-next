"""Shared bits of the weathering scripts: options, the CPU switch, image sheets."""
import os
import sys

import numpy as np

from lib import compat, img

_orig_setup = compat.setup_hip


def options(argv=None):
    argv = sys.argv[sys.argv.index("--") + 1:] if argv is None and "--" in sys.argv else (argv or [])
    opt, pos = {}, []
    for a in argv:
        if a.startswith("--"):
            k, _, v = a[2:].partition("=")
            opt[k] = v or "1"
        else:
            pos.append(a)
    if "cpu" in opt:
        use_cpu()
    return opt, pos


def use_cpu():
    """Cycles on the CPU for everything in this run (the GPU is shared with other renders; lib and wb are not edited:
    their device choice is replaced from here)."""
    os.environ["TTD_WMASK_DEVICE"] = "CPU"
    os.environ["TTD_GPU_LOCK"] = r"C:\ttd\locks\cpu_weather.lock"      # CPU renders need not queue for the GPU
    if "lib.gpulock" in sys.modules:
        sys.modules["lib.gpulock"].LOCK_PATH = os.environ["TTD_GPU_LOCK"]
    compat.setup_hip = lambda scene=None, want_gpu=True: _orig_setup(scene, False)


def side_by_side(paths, out, labels=None, height=None, gap=6, quality=88, cols=None):
    """Joins images left to right (or in `cols` columns) with a thin gap and optional labels; writes a JPG."""
    ims = [img.load(p)[..., :3] for p in paths]
    if height:
        ims = [img.resize(a, int(round(a.shape[1] * height / a.shape[0])), height, "lanczos") for a in ims]
    if labels:
        for a, s in zip(ims, labels):
            if s:
                img.rect(a, 0, 0, img.text_width(s, 2) + 16, 26, (0.05, 0.05, 0.05))
                img.text(a, 8, 6, s.upper(), scale=2, shadow=False)
    cols = cols or len(ims)
    rows = []
    for r in range(0, len(ims), cols):
        row = ims[r:r + cols]
        h = max(a.shape[0] for a in row)
        parts = []
        for i, a in enumerate(row):
            if a.shape[0] != h:
                a = np.pad(a, ((0, h - a.shape[0]), (0, 0), (0, 0)))
            parts.append(a)
            if i < len(row) - 1:
                parts.append(np.full((h, gap, 3), 0.05, np.float32))
        rows.append(np.concatenate(parts, 1))
    w = max(r.shape[1] for r in rows)
    rows = [np.pad(r, ((0, 0), (0, w - r.shape[1]), (0, 0))) for r in rows]
    sheet = rows[0]
    for r in rows[1:]:
        sheet = np.concatenate([sheet, np.full((gap, w, 3), 0.05, np.float32), r], 0)
    img.save_jpg(out, sheet, quality)
    return out
