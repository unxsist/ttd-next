"""Follow-through for what hangs from a body: manes, tails, feather on a cart horse's legs, skirts, coat tails, a flag.

A sculpt tags such parts (common.Field.soft = (group, fn(P) -> softness 0..1): 0 where it is fixed to the body, 1 at its free
end). The rig skins them like everything else; then every soft vertex is made to *follow* its skinned path through a damped
spring instead of riding on it: stiff near the root, slow at the free end. So a hem arrives after the leg that moved it and
swings a little past, a tail goes on swinging when the quarters have stopped, and nothing changes for the body itself.

A looping clip is solved in the frequency domain (the spring's response to a periodic path is exact there, so the loop has no
seam and needs no run-in); a clip that plays once is integrated in time from rest.
"""
import numpy as np

# group: (natural frequency at the free end in Hz, damping ratio, how far the free end may sag back against the travel, in seconds of travel)
GROUPS = {
    "mane": (2.2, 0.50, 0.0),
    "tail": (0.95, 0.42, 0.02),
    "feather": (3.2, 0.50, 0.0),
    "hem": (1.7, 0.50, 0.02),           # a long skirt
    "coat": (1.9, 0.45, 0.02),          # coat tails, an apron, a shawl's ends
    "flag": (1.3, 0.35, 0.0),
    "fur": (3.0, 0.55, 0.0),
}
ROOT_HZ = 14.0          # at softness 0 a vertex follows at this frequency: as good as rigid for any movement a body makes


def softness(field, V, owner):
    """Per vertex: softness 0..1, the group's name ("" where there is none) and the layer offset (metres: how far outside the cloth under it a
    second layer of cloth stays), from the tags of the owning parts."""
    P = field.to_field(V)
    s = np.zeros(len(V), np.float32)
    g = np.array([""] * len(V), dtype=object)
    layer = np.zeros(len(V), np.float32)
    for pi in np.unique(owner):
        tag = field.parts[pi].get("soft")
        if not tag:
            continue
        m = owner == pi
        s[m] = np.clip(np.asarray(tag[1](P[m]), np.float32), 0.0, 1.0)
        g[m] = tag[0]
        if len(tag) > 2:
            layer[m] = tag[2]
    return s, g, layer


def _sm(x):
    x = np.clip(x, 0.0, 1.0)
    return x * x * (3 - 2 * x)


# the stretches of a leg that push a skirt: from, to, radius at each end, samples, how far along (the toe itself slides under a hem: the instep pushes)
# (the heel is left out: it comes up inside the skirt behind, and counted as a push it gave every walker a train)
LEG = (("hip", "knee", 0.090, 0.064, 5, 1.0), ("knee", "ankle", 0.064, 0.046, 5, 1.0), ("ankle", "toe", 0.046, 0.036, 3, 0.55))
BONE_OF = {"hip": "thigh", "knee": "shin", "ankle": "foot", "toe": "foot"}


def skirt(P, clip, ctx):
    """A hanging skirt (group "hem") as cloth, not as part of the legs. Skinned to thighs and shins a skirt swings like a bell cast in one
    piece. Here every vertex below the hips hangs plumb from the waist (it goes where the pelvis goes and turns with it, and takes none of its
    tilt), and the legs push it: at each height the cloth stands at least as far out, in its own direction from the body's axis, as the
    furthest part of either leg at that height *or above it* (cloth pushed out by a knee hangs straight down from the knee; it does not fall
    back in under it). Where it is pushed out it also rides up a little, since the cloth is no longer. The top of the skirt stays the waist's.
    cloth.follow then makes the hem late. For a human rig (motion.Human)."""
    G = ctx["group"]
    m = np.flatnonzero(G == "hem")
    if len(m) == 0:
        return P
    J, V, T, k = ctx["R"].J, ctx["V"], ctx["T"], ctx["k"]
    lay = ctx["layer"][m].astype(np.float64)
    b = V[m].astype(np.float64)
    rb = b[:, :2] - J["pelvis"][:2]
    Rb = np.maximum(np.linalg.norm(rb, axis=1), 1e-6)
    nb = rb / Rb[:, None]
    z_top, z_hem = b[:, 2].max(), b[:, 2].min()
    down = np.clip((z_top - b[:, 2]) / max(z_top - z_hem, 1e-6), 0.0, 1.0)
    ride = 1.0 - _sm((z_top - b[:, 2]) / (0.34 * k))
    out = np.array(P, np.float32, copy=True)
    w = 0.012 * k
    for f in range(len(P)):
        Tf = T[f]
        Rp, tp = Tf["pelvis"]
        pel = Rp @ J["pelvis"] + tp
        yaw = np.arctan2(Rp[1, 0], Rp[0, 0])
        c, s_ = np.cos(yaw), np.sin(yaw)
        nt = np.stack([c * nb[:, 0] - s_ * nb[:, 1], s_ * nb[:, 0] + c * nb[:, 1]], 1)
        zv = b[:, 2] + (pel[2] - J["pelvis"][2])
        Q, r = [], []
        for e in "lr":
            pt = {nm: Tf[BONE_OF[nm] + "_" + e][0] @ J[nm + "_" + e] + Tf[BONE_OF[nm] + "_" + e][1] for nm in BONE_OF}
            for a_, b_, ra, rb_, cnt, far in LEG:
                for t in np.linspace(0.0, far, cnt):
                    Q.append(pt[a_] + (pt[b_] - pt[a_]) * t)
                    r.append((ra + (rb_ - ra) * t) * k)
        Q, r = np.array(Q), np.array(r)
        proj = nt @ (Q[:, :2] - pel[:2]).T + r[None, :]
        proj = np.where(Q[None, :, 2] >= zv[:, None] - 0.06 * k, proj, -1e9)
        need = proj.max(1) + (0.014 + lay) * k
        Rn = Rb + w * np.logaddexp(0.0, (need - Rb) / w)                 # a soft maximum: its own place where the legs are clear, theirs where they push
        lift = 0.30 * (Rn - Rb) * down
        tent = np.concatenate([pel[:2] + nt * Rn[:, None], (zv + lift)[:, None]], 1)
        out[f, m] = ride[:, None] * P[f, m] + (1.0 - ride[:, None]) * tent
    return out


def _response(f, f0, zeta):
    """A mass on a spring and damper whose other end is moved: how much of a movement at frequency f it passes on (complex)."""
    w, w0 = 2 * np.pi * f, 2 * np.pi * f0
    return (w0 * w0 + 2j * zeta * w0 * w) / (w0 * w0 - w * w + 2j * zeta * w0 * w)


def follow(P, soft, group, loop=True, fps=30, travel=None, floor=None, smooth_edges=None):
    """P (frames, verts, 3) skinned positions -> the same with the soft vertices following through.
      soft, group  from softness()
      travel       (3,) metres per second the figure really moves (a clip played on the spot): the free ends hang back against it
      floor        the lowest z a soft vertex may reach (hems never go into the ground)"""
    P = np.asarray(P, np.float32)
    out = P.copy()
    n = len(P)
    for name in sorted(set(group[soft > 1e-3])):
        f_tip, zeta, sag = GROUPS[name]
        m = np.flatnonzero((group == name) & (soft > 1e-3))
        s = soft[m].astype(np.float64)
        f0 = ROOT_HZ * (f_tip / ROOT_HZ) ** s                         # (verts,)
        X = P[:, m, :].astype(np.float64)
        if loop:
            F = np.fft.rfft(X, axis=0)                                # (freqs, verts, 3)
            fr = np.fft.rfftfreq(n, 1.0 / fps)                        # Hz
            H = _response(fr[:, None], f0[None, :], zeta)             # (freqs, verts)
            H[0] = 1.0
            Y = np.fft.irfft(F * H[:, :, None], n=n, axis=0)
        else:
            Y = np.empty_like(X)
            y, v = X[0].copy(), np.zeros_like(X[0])
            w0 = (2 * np.pi * f0)[:, None]
            sub = 6
            dt = 1.0 / fps / sub
            for i in range(n):
                x0 = X[i - 1] if i else X[0]
                for k in range(sub):
                    x = x0 + (X[i] - x0) * (k + 1) / sub
                    xv = (X[i] - x0) * fps
                    a = w0 * w0 * (x - y) + 2 * zeta * w0 * (xv - v)
                    v = v + a * dt
                    y = y + v * dt
                Y[i] = y
        if travel is not None and sag > 0.0:
            Y = Y - np.asarray(travel, np.float64)[None, None, :] * (sag * s * s)[None, :, None]
        if floor is not None:
            Y[:, :, 2] = np.maximum(Y[:, :, 2], floor)
        out[:, m, :] = Y.astype(np.float32)
    return out
