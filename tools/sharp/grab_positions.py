#!/usr/bin/env python3
"""s3b-sharp: the screen place of the engine and the wagons per frame in a real-time grab (grab.csv: each frame's
train.trace line, the drawn vehicles projected by the game; grab_measure.py checks the rendered image against it).
On a straight run at a steady speed each vehicle's step a frame should be flat: stepping, a sawtooth or a wagon that
holds its place for a frame shows as spikes in the step or in its change.
Usage: python grab_positions.py DIR OUT.png [--label TEXT]   prints per vehicle: median step, its spread, worst change."""
import argparse, math, os
import matplotlib; matplotlib.use('Agg')
import matplotlib.pyplot as plt

ap = argparse.ArgumentParser(); ap.add_argument('dir'); ap.add_argument('out'); ap.add_argument('--label', default='')
a = ap.parse_args()
rows = []
for line in open(os.path.join(a.dir, 'grab.csv')):
    if not line[0].isdigit(): continue
    p = line.strip().split(','); note = p[7:]
    px = [(float(note[11 + 2 * k]), float(note[12 + 2 * k])) for k in range((len(note) - 11) // 2)]
    rows.append((int(p[0]), float(note[2]), px))
nv = min(len(r[2]) for r in rows)
names = ['engine'] + [f'wagon {k}' for k in range(1, nv)]
# moving frames: the engine's place changes from the frame before and to the next
mv = [i for i in range(1, len(rows) - 1) if math.dist(rows[i][2][0], rows[i - 1][2][0]) > 1e-3 and math.dist(rows[i + 1][2][0], rows[i][2][0]) > 1e-3]
fig, ax = plt.subplots(3, 1, figsize=(10, 8), sharex=True)
cols = ['#222', '#c0392b', '#1f6f8b', '#27ae60', '#8e44ad', '#d35400']
lines = []
for v in range(nv):
    xs = [rows[i][0] for i in mv]
    st = [math.dist(rows[i + 1][2][v], rows[i][2][v]) for i in mv]
    d2 = [abs(st[k + 1] - st[k]) for k in range(len(st) - 1)]
    ax[0].plot(xs, [rows[i][2][v][0] for i in mv], '.', ms=2, color=cols[v % 6], label=names[v])
    ax[1].plot(xs, st, '-', lw=0.8, color=cols[v % 6], label=names[v])
    ax[2].plot(xs[:-1], d2, '-', lw=0.8, color=cols[v % 6], label=names[v])
    s = sorted(st); m = s[len(s) // 2] if s else float('nan')
    sd = (sum((x - sum(st) / len(st)) ** 2 for x in st) / len(st)) ** 0.5 if st else float('nan')
    lines.append(f"{names[v]}: step median {m:.2f} px, spread {sd:.2f}, worst change {max(d2) if d2 else float('nan'):.2f} px, frames {len(st)}")
ax[0].set_ylabel('screen x (px)'); ax[1].set_ylabel('step a frame (px)'); ax[2].set_ylabel('change of step (px)')
ax[2].set_xlabel('frame'); ax[0].legend(fontsize=7, ncol=nv)
fig.suptitle(f"{a.label or os.path.basename(os.path.normpath(a.dir))}: each vehicle's place on the screen, frame by frame (moving frames)", fontsize=10)
fig.tight_layout(); fig.savefig(a.out, dpi=80)
print((a.label or os.path.basename(os.path.normpath(a.dir))) + ': ' + '; '.join(lines))
