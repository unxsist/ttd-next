#!/usr/bin/env python3
"""s3b-sharp: measures a real-time grab (game/Source/Waybill/Public/WbFrameGrab.h).

Reads <dir>/grab.csv and the PNG crops. Each grab.csv line carries the crop's origin and the train.trace line of that
frame (the drawn vehicles of the traced train on the screen, projected by the game). The game is paused part way
through a grab, so the frames split into moving and standing (the traced vehicle's projected place no longer changes).

Per frame it measures, on the luminance of a box on the grabbed wagon (train.grab_vehicle, its middle 1.5 m above the
rail, the box sized from the distance to its neighbour):
  sharp  the mean squared Laplacian (fine detail; a smear lowers it)
  grad   the mean squared gradient (edge contrast)
and from the image itself where the wagon really is: the shift of the box between consecutive frames by
cross-correlation (sub-pixel), added to the crop's own move, against the game's projected step.

Usage: uv run --with numpy --with pillow --with matplotlib python tools/sharp/grab_measure.py DIR [--vehicle 2] [--plot out.png]
Prints a summary line (moving/standing sharpness ratio, steps) and writes DIR/measure.csv.
"""
import argparse, csv, math, os, sys
import numpy as np
from PIL import Image

def lum(path):
    a = np.asarray(Image.open(path).convert('RGB'), dtype=np.float32) / 255.0
    return 0.2126 * a[..., 0] + 0.7152 * a[..., 1] + 0.0722 * a[..., 2]

def laplace(L):
    return (-4 * L[1:-1, 1:-1] + L[:-2, 1:-1] + L[2:, 1:-1] + L[1:-1, :-2] + L[1:-1, 2:])

def grad2(L):
    gx = L[1:-1, 2:] - L[1:-1, :-2]
    gy = L[2:, 1:-1] - L[:-2, 1:-1]
    return gx * gx + gy * gy

def box(L, cx, cy, w, h):
    x0, y0 = int(round(cx - w / 2)), int(round(cy - h / 2))
    if x0 < 1 or y0 < 1 or x0 + w >= L.shape[1] - 1 or y0 + h >= L.shape[0] - 1:
        return None
    return L[y0:y0 + h, x0:x0 + w]

def shift(a, b, r=12):
    """Where a's middle part lies in b (b = a moved by (dx, dy)), by normalised cross-correlation, sub-pixel."""
    h, w = a.shape
    t = a[r:h - r, r:w - r]
    t = (t - t.mean()) / (t.std() + 1e-6)
    best = None
    scores = np.full((2 * r + 1, 2 * r + 1), -9.0)
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            s = b[r + dy:h - r + dy, r + dx:w - r + dx]
            s = (s - s.mean()) / (s.std() + 1e-6)
            scores[dy + r, dx + r] = float((t * s).mean())
    iy, ix = np.unravel_index(np.argmax(scores), scores.shape)
    def sub(c, m, p):
        d = m - 2 * c + p
        return 0.0 if abs(d) < 1e-9 else 0.5 * (m - p) / d
    fx = sub(scores[iy, ix], scores[iy, ix - 1], scores[iy, ix + 1]) if 0 < ix < 2 * r else 0.0
    fy = sub(scores[iy, ix], scores[iy - 1, ix], scores[iy + 1, ix]) if 0 < iy < 2 * r else 0.0
    return ix - r + fx, iy - r + fy, scores[iy, ix]

def subbox(L, cx, cy, w, h):
    """A w x h box whose middle is at (cx, cy) (fractional), at whole pixels; returns it and the fractional rest."""
    ix, iy = int(math.floor(cx)), int(math.floor(cy))
    B = box(L, ix + 0.5, iy + 0.5, w, h) if False else None
    x0, y0 = ix - w // 2, iy - h // 2
    if x0 < 1 or y0 < 1 or x0 + w >= L.shape[1] - 1 or y0 + h >= L.shape[0] - 1:
        return None, 0.0, 0.0
    return L[y0:y0 + h, x0:x0 + w], cx - ix, cy - iy

def fshift(R, dx, dy):
    """R moved by (dx, dy) pixels (Fourier shift, fractional)."""
    h, w = R.shape
    fy, fx = np.fft.fftfreq(h)[:, None], np.fft.fftfreq(w)[None, :]
    return np.real(np.fft.ifft2(np.fft.fft2(R) * np.exp(-2j * np.pi * (fx * dx + fy * dy))))

def fit_blur(B, R, fx, fy, m=6):
    """The Gaussian blur (sigma, px) and the offset (px, around the projected place) that best turn the standing wagon R
    (its fractional rest fx, fy taken out) into B: a smear shows as a larger sigma, a wrong place as an offset."""
    h, w = R.shape
    gy, gx = np.fft.fftfreq(h)[:, None], np.fft.fftfreq(w)[None, :]
    FR = np.fft.fft2(R - R.mean())
    Bc = (B - B.mean())[m:-m, m:-m]
    best = (1e9, 0.0, 0.0, 0.0)
    G1 = np.exp(-2 * (np.pi * 1.0) ** 2 * (gx * gx + gy * gy))
    def err(ox, oy, G):
        P = FR * np.exp(-2j * np.pi * (gx * (fx + ox) + gy * (fy + oy)))
        return float(((np.real(np.fft.ifft2(P * G))[m:-m, m:-m] - Bc) ** 2).mean())
    o = min(((err(ox, oy, G1), ox, oy) for ox in np.arange(-2.0, 2.01, 0.5) for oy in np.arange(-2.0, 2.01, 0.5)))
    o = min(((err(ox, oy, G1), ox, oy) for ox in np.arange(o[1] - 0.25, o[1] + 0.26, 0.125) for oy in np.arange(o[2] - 0.25, o[2] + 0.26, 0.125)))
    for s in (0.0, 0.5, 1.0, 1.5, 2.0, 3.0):
        G = np.exp(-2 * (np.pi * s) ** 2 * (gx * gx + gy * gy))
        e = err(o[1], o[2], G)
        if e < best[0]: best = (e, s, o[1], o[2])
    # refine sigma at the best offset
    e0, s0, ox, oy = best
    P = FR * np.exp(-2j * np.pi * (gx * (fx + ox) + gy * (fy + oy)))
    for s in np.arange(max(0.0, s0 - 0.5), s0 + 0.51, 0.05):
        G = np.exp(-2 * (np.pi * s) ** 2 * (gx * gx + gy * gy))
        e = float(((np.real(np.fft.ifft2(P * G))[m:-m, m:-m] - Bc) ** 2).mean())
        if e < best[0]: best = (e, float(s), ox, oy)
    return best[1], best[2], best[3], best[0]

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('dir')
    ap.add_argument('--vehicle', type=int, default=2)
    ap.add_argument('--plot')
    ap.add_argument('--label', default='')
    a = ap.parse_args()
    rows = []
    with open(os.path.join(a.dir, 'grab.csv')) as f:
        for line in f:
            if line.startswith('#') or line.startswith('index'):
                continue
            p = line.strip().split(',')
            idx, frame, t, x0, y0, w, h = int(p[0]), int(p[1]), float(p[2]), int(p[3]), int(p[4]), int(p[5]), int(p[6])
            note = p[7:]
            # note: part, clock, dt ms, alpha, speed, eye x y z, game, render, gpu, then x,y per vehicle
            dt = float(note[2]); alpha = float(note[3]); speed = int(note[4])
            px = [(float(note[11 + 2 * k]), float(note[12 + 2 * k])) for k in range((len(note) - 11) // 2)]
            rows.append(dict(idx=idx, frame=frame, t=t, x0=x0, y0=y0, w=w, h=h, dt=dt, alpha=alpha, speed=speed, px=px, clock=float(note[1])))
    name = os.path.basename(os.path.normpath(a.dir))
    v = a.vehicle
    # standing frames: the traced vehicle's projected place no longer moves (the game is paused)
    for i, r in enumerate(rows):
        prev = rows[i - 1]['px'][v] if i else None
        r['still'] = prev is not None and abs(r['px'][v][0] - prev[0]) < 1e-3 and abs(r['px'][v][1] - prev[1]) < 1e-3
    # the box: from the neighbour's distance (vehicle centres), the wagon's middle part
    def spacing(r):
        n = v + 1 if v + 1 < len(r['px']) else v - 1
        return math.dist(r['px'][v], r['px'][n])
    out = []
    Ls = {}
    for r in rows:
        Ls[r['idx']] = lum(os.path.join(a.dir, f"{name}_{r['idx']:04d}.png"))
    for i, r in enumerate(rows):
        L = Ls[r['idx']]
        sp = spacing(r)
        bw, bh = max(12, int(sp * 0.55)), max(8, int(sp * 0.28))
        cx, cy = r['px'][v][0] - r['x0'], r['px'][v][1] - r['y0']
        B = box(L, cx, cy, bw, bh)
        r['sharp'] = float((laplace(B) ** 2).mean()) if B is not None else float('nan')
        r['grad'] = float(grad2(B).mean()) if B is not None else float('nan')
        # the image's own step: where this frame's box lies in the next frame (plus the crop's move)
        r['img_dx'] = r['img_dy'] = float('nan'); r['ncc'] = float('nan')
        if i + 1 < len(rows):
            n = rows[i + 1]
            Bn = box(Ls[n['idx']], cx, cy, bw + 24, bh + 24)
            Bb = box(L, cx, cy, bw + 24, bh + 24)
            if Bn is not None and Bb is not None:
                dx, dy, s = shift(Bb, Bn, 12)
                r['img_dx'] = dx - (n['x0'] - r['x0']); r['img_dy'] = dy - (n['y0'] - r['y0'])
                r['img_dx'] = -r['img_dx'] if False else r['img_dx']
                r['ncc'] = s
                # crop origins move the content the other way: screen step = content shift in crop + origin change
                r['img_dx'] = dx + (n['x0'] - r['x0']); r['img_dy'] = dy + (n['y0'] - r['y0'])
            r['proj_dx'] = n['px'][v][0] - r['px'][v][0]; r['proj_dy'] = n['px'][v][1] - r['px'][v][1]
        out.append(r)
    # the blur against the last (settled, standing) frame: its wagon box is the reference
    ref = out[-1]
    rsp = spacing(ref)
    bw, bh = max(16, int(rsp * 0.7)), max(12, int(rsp * 0.36))
    R, rfx, rfy = subbox(Ls[ref['idx']], ref['px'][v][0] - ref['x0'], ref['px'][v][1] - ref['y0'], bw, bh)
    for k, r in enumerate(out):
        r['sigma'] = r['offx'] = r['offy'] = r['err'] = float('nan')
        if R is None or (k % 3 and k != len(out) - 1): continue
        B, fx, fy = subbox(Ls[r['idx']], r['px'][v][0] - r['x0'], r['px'][v][1] - r['y0'], bw, bh)
        if B is None: continue
        r['sigma'], r['offx'], r['offy'], r['err'] = fit_blur(B, R, fx - rfx, fy - rfy)
    mov = [r for r in out if not r['still'] and not math.isnan(r['sharp'])]
    std = [r for r in out if r['still'] and not math.isnan(r['sharp'])]
    settled = std[20:] if len(std) > 40 else std[len(std) // 2:]
    def med(xs):
        xs = sorted(x for x in xs if not math.isnan(x)); return xs[len(xs) // 2] if xs else float('nan')
    ms, ss = med([r['sharp'] for r in mov]), med([r['sharp'] for r in settled])
    mg, sg = med([r['grad'] for r in mov]), med([r['grad'] for r in settled])
    with open(os.path.join(a.dir, 'measure.csv'), 'w') as f:
        f.write('idx,frame,clock,dt,alpha,still,x,y,sharp,grad,proj_dx,proj_dy,img_dx,img_dy,ncc,sigma,offx,offy,err\n')
        for r in out:
            f.write(f"{r['idx']},{r['frame']},{r['clock']:.6f},{r['dt']:.3f},{r['alpha']:.4f},{int(r['still'])},{r['px'][v][0]:.3f},{r['px'][v][1]:.3f},{r['sharp']:.6g},{r['grad']:.6g},{r.get('proj_dx', float('nan')):.3f},{r.get('proj_dy', float('nan')):.3f},{r['img_dx']:.3f},{r['img_dy']:.3f},{r['ncc']:.3f},{r['sigma']:.3f},{r['offx']:.3f},{r['offy']:.3f},{r['err']:.6g}\n")
    # steps along the way, moving frames only (both neighbours moving)
    steps = [(r, out[i + 1]) for i, r in enumerate(out[:-1]) if not r['still'] and not out[i + 1]['still']]
    pstep = [math.hypot(r['proj_dx'], r['proj_dy']) for r, _ in steps]
    istep = [math.hypot(r['img_dx'], r['img_dy']) for r, _ in steps if not math.isnan(r['img_dx'])]
    err = [math.hypot(r['img_dx'] - r['proj_dx'], r['img_dy'] - r['proj_dy']) for r, _ in steps if not math.isnan(r['img_dx'])]
    dts = [r['dt'] for r in out if not r['still']]
    msig = med([r['sigma'] for r in mov]); ssig = med([r['sigma'] for r in settled[:-1]])
    # the wagon's place as rendered = the projected place + the fitted offset: on a smooth line the offset stays put
    offs = [(r['offx'], r['offy']) for r in mov if not math.isnan(r['offx'])]
    spread = float(np.hypot(np.std([o[0] for o in offs]), np.std([o[1] for o in offs]))) if len(offs) > 2 else float('nan')
    print(f"{a.label or name}: blur sigma moving {msig:.2f} px, standing {ssig:.2f} px; rendered place off the projected line: spread {spread:.2f} px over {len(offs)} moving frames")
    print(f"{a.label or name}: moving {len(mov)}, standing {len(std)} (settled {len(settled)}); sharpness moving/standing "
          f"{ms / ss:.3f} (laplacian {ms:.3g} / {ss:.3g}), edge {mg / sg:.3f}; step proj median {med(pstep):.2f} px, image "
          f"{med(istep):.2f} px, |image-proj| median {med(err):.2f} p95 {sorted(err)[int(len(err) * .95)] if err else float('nan'):.2f}; "
          f"frame ms median {med(dts):.2f} max {max(dts) if dts else 0:.1f}")
    if a.plot:
        import matplotlib; matplotlib.use('Agg')
        import matplotlib.pyplot as plt
        fig, ax = plt.subplots(3, 1, figsize=(10, 8), sharex=True)
        idx = [r['idx'] for r in out]
        ax[0].plot(idx, [r['sharp'] for r in out], '.-', ms=3, lw=0.6, color='#1f6f8b')
        ax[0].set_ylabel('wagon detail\n(Laplacian energy)')
        a2 = ax[0].twinx(); a2.plot(idx, [r['sigma'] for r in out], '-', lw=1.2, color='#c0392b'); a2.set_ylabel('blur sigma (px)', color='#c0392b'); a2.set_ylim(0, 3.2)
        ax[0].axhline(ss, color='#888', lw=0.8, ls='--'); ax[0].text(idx[0], ss, ' standing, settled', va='bottom', fontsize=8, color='#555')
        ax[1].plot(idx, [r.get('proj_dx', float('nan')) for r in out], '-', lw=0.8, color='#999', label='game: projected step x')
        ax[1].plot(idx, [r['img_dx'] for r in out], '.', ms=3, color='#c0392b', label='image: measured step x')
        ax[1].plot(idx, [r.get('proj_dy', float('nan')) for r in out], '-', lw=0.8, color='#bbb', label='game: projected step y')
        ax[1].plot(idx, [r['img_dy'] for r in out], '.', ms=3, color='#2e86c1', label='image: measured step y')
        ax[1].set_ylabel('screen step a frame (px)'); ax[1].legend(fontsize=7, ncol=2, loc='upper right')
        ax[2].plot(idx, [r['dt'] for r in out], '.-', ms=2, lw=0.5, color='#555')
        ax[2].set_ylabel('frame time (ms)'); ax[2].set_xlabel('frame'); ax[2].set_ylim(0, max(40, max(r['dt'] for r in out) * 1.05))
        fig.suptitle(f"{a.label or name}: the grabbed wagon frame by frame (moving, then paused)", fontsize=10)
        fig.tight_layout(); fig.savefig(a.plot, dpi=90)

if __name__ == '__main__':
    main()
