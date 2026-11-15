"""More movement for people: talking, the guard's flag, the porter and his truck, sitting, driving, and work with tools.

A held tool is its own bone ("tool"): the clip places the tool, and the hands reach to its grips (gear.py puts the grip
points among the joints), so two hands on a shaft stay on the shaft.
"""
import math

import numpy as np

import motion
from motion import I3
from rig import align, bump, rot, rx, ry, rz, smooth, sway, wave


def keyed(u, keys):
    """Smooth periodic interpolation through [(u, value), ...] (u ascending in 0..1; values numbers or arrays)."""
    n = len(keys)
    i = n - 1
    for j in range(n):
        if keys[j][0] <= u:
            i = j
    if u < keys[0][0]:
        i = n - 1
    a, b = keys[i], keys[(i + 1) % n]
    span = (b[0] - a[0]) % 1.0 or 1.0
    w = smooth(((u - a[0]) % 1.0) / span)
    return np.asarray(a[1], float) * (1 - w) + np.asarray(b[1], float) * w


def tool_pose(H, low, direction, roll=0.0):
    """(R, t) for the tool bone: its lower grip at `low`, the line from lower to upper grip along `direction`, turned by roll about that line."""
    J = H.J
    d = np.asarray(direction, float)
    d = d / np.linalg.norm(d)
    R = rot(d, roll) @ align(J["tool_top"] - J["tool_low"], d)
    return R, np.asarray(low, float) - R @ J["tool_low"]


def hold(H, p, R, t, low_hand="r", top_hand="l", poles=None, bone="tool"):
    """Puts the tool in the pose and both hands on its grips."""
    p[bone] = (R, t)
    for e, pt in ((low_hand, "tool_low"), (top_hand, "tool_top")):
        if e is None:
            continue
        sd = 1 if e == "l" else -1
        a = dict(p.get("arm_" + e, H.arm_down(sd)))
        a["reach"] = (R @ H.J[pt] + t, 1.0, (poles or {}).get(e, np.array([sd * 0.8, 0.9, -0.5])))
        p["arm_" + e] = a
    return p


def stance(H, p, lean=0.0, drop=0.0, twist=0.0, shift=(0.0, 0.0), feet=None, roll=0.0, spine_share=0.5):
    """A working body: the pelvis dropped and shifted, the back bent by `lean` (shared between hips and spine), the shoulders turned by `twist`.
    feet: {"l": (dx, dy), "r": (dx, dy)} moves the planted feet from where they stand at rest."""
    k = H.k
    p["pelvis_off"] = np.array([shift[0] * k, shift[1] * k, -drop * k])
    p["pelvis_R"] = rz(twist * 0.25) @ ry(roll) @ rx(lean * (1 - spine_share))
    p["spine"] = rz(twist * 0.35) @ rx(lean * spine_share * 0.55)
    p["chest"] = rz(twist * 0.40) @ rx(lean * spine_share * 0.45)
    p["head"] = rx(-lean * 0.45) @ rz(-twist * 0.5)
    for e in "lr":
        d = (feet or {}).get(e, (0.0, 0.0))
        p["leg_" + e] = {"ankle": H.J["ankle_" + e] + np.array([d[0] * k, d[1] * k, 0.0])}
    return p


# ---------------------------------------------------------------- talking

def talk(H, n, seed=0, side=None):
    """Standing and talking to someone: the idle underneath, the head turned to the listener, the hands making the points."""
    r = np.random.RandomState(seed * 11 + 5)
    k = H.k
    base = motion.idle(H, n, seed=seed + 40, gesture=None, look=0.35, shifts=1)
    to = (1 if r.rand() < 0.5 else -1) if side is None else side
    beats = sorted(r.uniform(0, 1, 5))
    hands = [("l" if r.rand() < 0.45 else "r") for _ in beats]
    out = []
    for f, p in enumerate(base):
        u = f / n
        H.solve(p)
        L = H.last
        nodz = sum(bump(u, t + 0.01, 0.015, 0.01, 0.03) for t in beats)
        p["head"] = p["head"] @ rz(to * 16.0) @ rx(4.0 * nodz) @ ry(to * 3.0 * wave(u, 2))
        p["chest"] = p["chest"] @ rz(to * 7.0)
        for t0, e in zip(beats, hands):
            sd = 1 if e == "l" else -1
            g = bump(u, t0, 0.03, 0.05, 0.05)
            if g <= 0:
                continue
            w = wave((u - t0) % 1.0, 9)
            tgt = L["chest"] + L["Rc"] @ np.array([sd * (0.16 + 0.03 * w) * k, (-0.26 - 0.02 * w) * k, (-0.06 + 0.035 * w) * k])
            a = dict(p["arm_" + e])
            a["reach"] = (tgt, g, np.array([sd * 1.0, 0.6, -0.6]))
            a["hand"] = rx(-20.0 * g) @ rz(sd * 25.0 * g)
            p["arm_" + e] = a
        out.append(p)
    return out


# ---------------------------------------------------------------- the guard

def flag_idle(H, n, seed=0):
    """The guard waiting: the flag held down by his side, rolled."""
    base = motion.idle(H, n, seed=seed, gesture=None, look=1.0, shifts=1)
    k = H.k
    for f, p in enumerate(base):
        u = f / n
        H.solve(p)
        w = H.last["wrist_r"]
        low = w + np.array([0.0, -0.03 * k, -0.06 * k])
        R, t = tool_pose(H, low, (0.05 + 0.03 * sway(u, seed + 5), -0.30, -1.0))
        hold(H, p, R, t, "r", None)
    return base


def flag_wave(H, n, seed=0):
    """Right of way: the flag goes up and is swung from side to side above his head, then comes down. The head follows the train."""
    k = H.k
    base = motion.idle(H, n, seed=seed + 3, gesture=None, look=0.0, shifts=1)
    for f, p in enumerate(base):
        u = f / n
        up = bump(u, 0.06, 0.10, 0.62, 0.12)
        sw = math.sin(2 * math.pi * 3.5 * max(0.0, min(1.0, (u - 0.14) / 0.64))) * smooth((u - 0.14) / 0.06) * (1 - smooth((u - 0.72) / 0.06))
        H.solve(p)
        w = H.last["wrist_r"]
        sh = H.last["shoulder_r"]
        low_dn = w + np.array([0.0, -0.03 * k, -0.06 * k])
        low_up = sh + np.array([(-0.10 + 0.20 * sw) * k, -0.16 * k, 0.50 * k])
        low = low_dn * (1 - up) + low_up * up
        d = np.array([0.05, -0.30, -1.0]) * (1 - up) + np.array([0.75 * sw, -0.12, 1.0]) * up
        R, t = tool_pose(H, low, d, roll=40.0 * sw * up)
        hold(H, p, R, t, "r", None, poles={"r": np.array([-1.0, 0.2, -0.3])})
        p["head"] = p["head"] @ rz(-22.0 * up) @ rx(-5.0 * up)
        p["chest"] = p["chest"] @ rz(-6.0 * up) @ ry(-3.0 * sw * up)
    return base


# ---------------------------------------------------------------- the porter and his sack truck

def truck_pose(H, axle, tilt, spin):
    """Bone transforms of the truck and of its wheels: the axle at `axle`, the frame tilted back by `tilt` degrees, the wheels turned by `spin` degrees."""
    A = H.J["truck_axle"]
    R = rx(-tilt)
    Rw = R @ rx(spin)
    return (R, np.asarray(axle, float) - R @ A), (Rw, np.asarray(axle, float) - Rw @ A)


def push(H, n, stride, seed=0):
    """Walking behind the sack truck, both hands on the top rail: the truck leans back on its wheels, and they turn with the ground."""
    k = H.k
    J = H.J
    poses = motion.walk(H, n, stride, "man", seed=seed, arm=0.0, lean=7.0, yaw=3.5, counter=0.6, bob=0.014)
    r_w = H.info["truck_wheel_r"]
    for f, p in enumerate(poses):
        u = f / n
        axle = np.array([0.0, -0.80 * k + 0.006 * k * math.sin(4 * math.pi * u), r_w])
        tr, wh = truck_pose(H, axle, 40.0 + 1.0 * math.sin(4 * math.pi * u + 0.5), math.degrees(stride * u / r_w))
        p["truck"], p["truck_wheel"] = tr, wh
        hd = tr[0] @ J["truck_handle"] + tr[1]
        for sd, e in ((1, "l"), (-1, "r")):
            a = H.arm_down(sd, bend=30.0)
            a["reach"] = (hd + np.array([sd * 0.14 * k, 0.0, 0.0]), 1.0, np.array([sd * 0.9, 0.9, -0.4]))
            p["arm_" + e] = a
    return poses


def pram_pose(H, spin, bob=0.0):
    """The pram where it was sculpted (in front of the figure, moving with it), its wheels turned by `spin` degrees about their own axles."""
    J = H.J
    t = np.array([0.0, 0.0, bob])
    out = {"truck": (np.eye(3), t)}
    for bone, A in (("truck_wheel", J["truck_axle"]), ("pram_wheel_f", J["pram_front"])):
        Rw = rx(spin)
        out[bone] = (Rw, A - Rw @ A + t)
    return out


def pram_push(H, n, stride, seed=0, style="woman"):
    """Walking behind a pram, both hands on its bar: it rolls ahead at her pace (the clip plays on the spot like a walk), the wheels turn by the
    ground they cover. Exported as the figure's `walk`, so the engine walks her with it."""
    k = H.k
    J = H.J
    poses = motion.walk(H, n, stride, style, seed=seed, arm=0.0, lean=4.0, yaw=2.5, counter=0.5, bob=0.012)
    r_w = H.info["truck_wheel_r"]
    for f, p in enumerate(poses):
        u = f / n
        p.update(pram_pose(H, math.degrees(stride * u / r_w), 0.002 * k * math.sin(4 * math.pi * u)))
        hd = J["truck_handle"]
        for sd, e in ((1, "l"), (-1, "r")):
            a = H.arm_down(sd, bend=35.0)
            a["reach"] = (hd + np.array([sd * 0.15 * k, 0.0, 0.0]), 1.0, np.array([sd * 0.9, 0.9, -0.4]))
            p["arm_" + e] = a
    return poses


def pram_idle(H, n, seed=0):
    """Waiting with the pram, one hand on its bar, rocking it a little now and then."""
    k = H.k
    J = H.J
    base = motion.idle(H, n, seed=seed, gesture="hip", look=1.0, shifts=1, side=1)
    for f, p in enumerate(base):
        u = f / n
        rock = 0.03 * k * math.sin(2 * math.pi * u * 3) * (0.5 + 0.5 * math.sin(2 * math.pi * u))
        pp = pram_pose(H, math.degrees(rock / H.info["truck_wheel_r"]))
        pp["truck"] = (np.eye(3), np.array([0.0, rock, 0.0]))
        for bone in ("truck_wheel", "pram_wheel_f"):
            R_, t_ = pp[bone]
            pp[bone] = (R_, t_ + np.array([0.0, rock, 0.0]))
        p.update(pp)
        a = dict(p["arm_r"])
        a["reach"] = (J["truck_handle"] + np.array([-0.12 * k, rock, 0.0]), 1.0, np.array([-0.9, 0.8, -0.3]))
        p["arm_r"] = a
    return base


def truck_idle(H, n, seed=0):
    """Waiting with the truck stood on its toe plate beside him, a hand on its top rail."""
    k = H.k
    J = H.J
    base = motion.idle(H, n, seed=seed, gesture="hip", look=1.0, shifts=1, side=1)
    side = np.array([-0.46 * k, -0.10 * k, J["truck_axle"][2]]) - np.array([0.0, (J["truck_axle"][1] - J["truck_handle"][1]), 0.0])
    for p in base:
        tr, wh = truck_pose(H, np.array([side[0], side[1] + (J["truck_axle"][1] - J["truck_handle"][1]) , J["truck_axle"][2]]), 0.0, 0.0)
        p["truck"], p["truck_wheel"] = tr, wh
        hd = tr[0] @ J["truck_handle"] + tr[1]
        a = dict(p["arm_r"])
        a["reach"] = (hd + np.array([0.02 * k, 0.0, 0.035 * k]), 1.0, np.array([-0.9, 0.8, -0.2]))
        p["arm_r"] = a
    return base


# ---------------------------------------------------------------- sitting

def sit(H, n, seed=0, read=False, drive=False):
    """On a bench or a cart seat: breathing, a look round, a shift of the weight, a foot that moves. read: the head stays down on the paper most of
    the time. drive: the body rides the cart's jolts and the hands work the reins."""
    r = np.random.RandomState(seed * 13 + 1)
    k = H.k
    J = H.J
    looks = [(r.uniform(0, 1), 0.05, r.uniform(0.06, 0.14), r.uniform(-38, 38), r.uniform(-4, 6)) for _ in range(2 if read else 3)]
    tap = "l" if r.rand() < 0.5 else "r"
    tap_at = r.uniform(0.1, 0.6)
    breaths = max(1, round(n / 30 / 4.0))
    out = []
    for f in range(n):
        u = f / n
        br = wave(u, breaths)
        yaw = sum(bump(u, t0, ri, ho, ri) * a for t0, ri, ho, a, _ in looks)
        nod = sum(bump(u, t0, ri, ho, ri) * b for t0, ri, ho, _, b in looks)
        jolt = (0.006 * wave(u, 7) + 0.004 * wave(u, 11, 0.3)) * k if drive else 0.0
        p = {"pelvis_off": np.array([0.006 * k * sway(u, seed + 1), 0.0, jolt]),
             "pelvis_R": ry(1.2 * sway(u, seed + 2) + (2.0 * wave(u, 3) if drive else 0.0)) @ rx(0.8 * sway(u, seed + 3)),
             "spine": rx(-0.5 * br) @ rz(yaw * 0.12), "chest": rx(-1.0 * br) @ rz(yaw * 0.2) @ ry(1.0 * sway(u, seed + 4)),
             "head": rz(yaw * 0.7) @ rx(nod + (-3.0 * (1 - abs(yaw) / 38.0) if read else 0.0) + (60.0 * jolt if drive else 0.0))}
        g = bump(u, tap_at, 0.03, 0.18, 0.03)
        lat = np.cross(H.foot_axis(tap)[0], (0.0, 0.0, 1.0))
        kh = J["heel_" + tap] - J["ankle_" + tap]
        R = rot(lat, 14.0 * g * (0.5 + 0.5 * wave(u, 22)))                 # the toe taps, the heel stays down
        p["leg_" + tap] = {"ankle": J["ankle_" + tap] + kh - R @ kh, "R": R}
        for sd, e in ((1, "l"), (-1, "r")):
            if drive:
                p["arm_" + e] = {"up": rx(-3.0 * wave(u, 3, 0.1 * sd) - 2.0 * wave(u, 7)), "fore": rx(-4.0 * wave(u, 5, 0.25 * sd))}
            else:
                p["arm_" + e] = {"up": rx(-1.0 * br), "fore": rx((-5.0 * bump(u, looks[0][0], 0.05, looks[0][2], 0.05)) if read else 1.5 * sway(u, seed + 6 + sd))}
        out.append(p)
    return out


# ---------------------------------------------------------------- work

def shovel(H, n, seed=0):
    """Shovelling from a heap in front to a pile on the left: thrust, lever, lift, turn and throw."""
    k = H.k
    J = H.J
    grip = np.linalg.norm(J["tool_low"] - J["tool_tip"])
    #        u     blade tip             shaft direction     lean  drop  twist roll
    K = [(0.00, (-0.10, -0.62, 0.25), (0.10, 0.50, 0.86), 18.0, 0.05, 0.0, 0.0),
         (0.20, (-0.05, -0.80, 0.02), (0.05, 0.55, 0.83), 42.0, 0.19, -6.0, 0.0),
         (0.33, (-0.05, -0.74, 0.08), (0.05, 0.78, 0.62), 35.0, 0.16, 0.0, 0.0),
         (0.50, (-0.10, -0.60, 0.60), (0.22, 0.86, 0.46), 14.0, 0.06, 14.0, 0.0),
         (0.64, (0.52, -0.30, 0.98), (-0.62, 0.62, 0.20), 7.0, 0.03, 50.0, 70.0),
         (0.80, (0.25, -0.50, 0.55), (-0.15, 0.62, 0.72), 12.0, 0.04, 22.0, 15.0)]
    out = []
    for f in range(n):
        u = f / n
        tip, d = keyed(u, [(q[0], q[1]) for q in K]) * k, keyed(u, [(q[0], q[2]) for q in K])
        lean, drop, twist, roll = (float(keyed(u, [(q[0], q[i]) for q in K])) for i in (3, 4, 5, 6))
        p = stance(H, {}, lean, drop, twist, shift=(0.0, -0.02 - 0.06 * lean / 40.0), feet={"l": (0.04, -0.20), "r": (-0.05, 0.12)})
        d = d / np.linalg.norm(d)
        R, t = tool_pose(H, tip + d * grip, d, roll)
        out.append(hold(H, p, R, t, "r", "l"))
    return out


def hoe(H, n, seed=0):
    """Hoeing a row: the blade is lifted, chopped in ahead and drawn back, three times, then a breath."""
    k = H.k
    J = H.J
    grip = np.linalg.norm(J["tool_low"] - J["tool_tip"])
    # the shaft passes the right hip: blade tip, shaft direction, lean, drop
    one = [(0.00, (-0.34, -1.00, 0.40), (0.15, 0.80, 0.58), 14.0, 0.04), (0.42, (-0.32, -1.08, 0.02), (0.14, 0.76, 0.63), 32.0, 0.12),
           (0.72, (-0.31, -0.80, 0.02), (0.14, 0.66, 0.74), 24.0, 0.09)]
    out = []
    for f in range(n):
        u = f / n
        v = (u / 0.78 * 3.0) % 1.0 if u < 0.78 else 0.0                     # three strokes, then the hoe held ready
        rest = bump(u, 0.80, 0.05, 0.10, 0.05)
        tip, d = keyed(v, [(q[0], q[1]) for q in one]) * k, keyed(v, [(q[0], q[2]) for q in one])
        lean, drop = float(keyed(v, [(q[0], q[3]) for q in one])), float(keyed(v, [(q[0], q[4]) for q in one]))
        lean, drop = lean * (1 - 0.6 * rest), drop * (1 - rest)
        tip = tip + np.array([0.05 * k * math.sin(2 * math.pi * u), 0.0, 0.18 * k * rest])
        p = stance(H, {}, lean, drop + 0.03, 6.0 * math.sin(2 * math.pi * v), shift=(0.0, -0.04), feet={"l": (0.02, -0.13), "r": (-0.03, 0.09)})
        p["head"] = p["head"] @ rz(30.0 * rest) @ rx(-8.0 * rest)
        d = d / np.linalg.norm(d)
        R, t = tool_pose(H, tip + d * grip, d)
        out.append(hold(H, p, R, t, "r", "l"))
    return out


def scythe(H, n, stride, seed=0):
    """Mowing: one long stroke from right to left with the whole trunk, the blade skimming the ground, back with the blade lifted, and a short step
    with each foot. Covers `stride` metres a loop."""
    k = H.k
    poses = motion.walk(H, n, stride, "old", seed=seed, arm=0.0, stance=0.80, lean=13.0, yaw=0.0, counter=0.0, roll=1.2, bob=0.006, shift=0.03, toe_off=14.0, heel=4.0,
                        clear=0.02, width=0.11)
    for f, p in enumerate(poses):
        u = f / n
        sweep = keyed(u, [(0.0, -40.0), (0.50, 44.0), (0.62, 40.0), (0.92, -38.0)])       # degrees about the mower, right to left and back
        lift = 0.10 * k * bump(u, 0.56, 0.10, 0.18, 0.12)
        pel = H.J["pelvis"] + np.asarray(p["pelvis_off"], float)
        Rz_ = rz(float(sweep))
        piv = np.array([pel[0], pel[1], 0.0])
        R = Rz_ @ rx(-3.0 * lift / (0.10 * k))
        t = piv + np.array([0.0, 0.0, lift]) - R @ np.array([H.J["pelvis"][0], H.J["pelvis"][1], 0.0])
        p["spine"] = p["spine"] @ rz(float(sweep) * 0.40)
        p["chest"] = p["chest"] @ rz(float(sweep) * 0.45)
        p["head"] = p["head"] @ rz(-float(sweep) * 0.55)
        hold(H, p, R, t, "r", "l", poles={"r": np.array([-1.0, 0.6, -0.3]), "l": np.array([1.0, 0.8, -0.2])})
    return poses


def hammer(H, n, seed=0):
    """At the anvil: three blows, the iron turned, a look at it. The left hand holds the work; the anvil does not move."""
    k = H.k
    J = H.J
    A = J["anvil_face"]
    hl = np.linalg.norm(J["tool_tip"] - J["tool_low"])
    blows = (0.10, 0.25, 0.40)
    out = []
    for f in range(n):
        u = f / n
        up = max(bump(u, b - 0.085, 0.05, 0.005, 0.03) for b in blows)          # raised before each blow
        hit = max(bump(u, b, 0.012, 0.01, 0.04) for b in blows)
        rest = bump(u, 0.50, 0.06, 0.36, 0.06)
        p = stance(H, {}, 16.0 - 6.0 * up + 5.0 * hit, 0.035 + 0.02 * hit, -8.0 * up, shift=(0.0, -0.04), feet={"l": (0.03, -0.14), "r": (-0.04, 0.10)})
        H.solve(p)
        sh = H.last["shoulder_r"]
        hand_up = sh + np.array([-0.06 * k, -0.20 * k, 0.16 * k])
        hand_dn = A + np.array([-0.10 * k, 0.26 * k, 0.12 * k])
        hand_rest = A + np.array([-0.16 * k, 0.30 * k, 0.20 * k])
        hand = hand_dn * (1 - up) + hand_up * up
        hand = hand * (1 - rest) + hand_rest * rest
        d_dn = (A + np.array([0.0, 0.0, 0.03 * k])) - hand_dn
        d = d_dn / np.linalg.norm(d_dn) * (1 - up) + np.array([0.05, -0.25, 1.0]) * up
        d = d * (1 - rest) + np.array([0.3, -0.9, 0.25]) * rest
        R, t = tool_pose(H, hand, d)
        hold(H, p, R, t, "r", None, poles={"r": np.array([-1.0, 0.7, -0.2])})
        a = H.arm_down(1, bend=40.0)
        a["reach"] = (J["work_end"] + np.array([0.0, 0.0, 0.012 * k * hit]), 1.0, np.array([1.0, 0.8, -0.3]))
        a["hand"] = rz(35.0 * bump(u, 0.52, 0.04, 0.05, 0.04))
        p["arm_l"] = a
        p["head"] = p["head"] @ rx(14.0 - 6.0 * up)
        p["anvil"] = (I3, np.zeros(3))
        out.append(p)
    return out


def fish(H, n, seed=0):
    """An angler on the bank: the rod held out over the water, small corrections, once a loop a lift of the tip."""
    k = H.k
    base = motion.idle(H, n, seed=seed, gesture=None, look=0.4, shifts=1, restless=0.5)
    for f, p in enumerate(base):
        u = f / n
        lift = bump(u, 0.55, 0.03, 0.05, 0.12)
        H.solve(p)
        pel = H.last["pelvis"]
        low = pel + np.array([-0.15 * k, 0.0, (0.07 + 0.05 * lift) * k])
        d = np.array([0.10 + 0.03 * sway(u, seed + 9), -1.0, 0.44 + 0.5 * lift + 0.03 * sway(u, seed + 8)])
        R, t = tool_pose(H, low, d)
        hold(H, p, R, t, "r", "l", poles={"r": np.array([-1.0, 0.8, 0.0]), "l": np.array([1.0, 0.3, -0.8])})
        p["head"] = p["head"] @ rx(6.0)
    return base


def carry_tool(H, poses, direction=(0.0, -0.55, -1.0), hand="r", drop=(0.0, -0.03, -0.06), seed=0):
    """Adds a tool carried in one hand to finished poses (a walk, an idle): the lower grip in the hand, the tool pointing along `direction`."""
    k = H.k
    n = len(poses)
    for f, p in enumerate(poses):
        H.solve(p)
        w = H.last["wrist_" + hand]
        d = np.asarray(direction, float) + np.array([0.04 * sway(f / n, seed + 5), 0.0, 0.0])
        R, t = tool_pose(H, w + np.asarray(drop, float) * k, d)
        hold(H, p, R, t, hand, None)
    return poses


def lean_on(H, n, seed=0, at=(-0.30, -0.30), tilt=7.0, gesture="scratch"):
    """A rest from work: the tool stood on the ground in front, the right hand on its top, the left free to wipe a brow."""
    k = H.k
    J = H.J
    base = motion.idle(H, n, seed=seed, gesture=gesture, look=1.0, shifts=1, side=1)
    R = ry(tilt) @ rx(-tilt * 0.6)
    foot = np.array([J["tool_low"][0], J["tool_low"][1], 0.0])
    t = np.array([at[0] * k, at[1] * k, 0.0]) - R @ foot
    for p in base:
        hold(H, p, R, t, None, "r", poles={"r": np.array([-1.0, 0.7, -0.4])})
    return base


def step_up(H, n, rise=0.30, advance=0.50, seed=0, lead="l"):
    """Boarding: from standing, one foot up onto a step `rise` metres higher, the body up and forward over it, the other foot after. Does not loop:
    the figure ends `advance` metres further (-Y) and `rise` higher (real metres, the same for every figure), and the clip's sidecar entry says so.
    A hand goes forward to a rail on the way."""
    k = H.k
    J = H.J
    # rise and advance are the coach's, not the figure's: a child climbs the same step as a man, with more of a climb
    other = "r" if lead == "l" else "l"
    sdl = 1 if lead == "l" else -1
    out = []
    for f in range(n):
        u = f / (n - 1)
        a = smooth(u / 0.30)                             # the leading foot goes up
        b = smooth((u - 0.22) / 0.58)                    # the body follows
        c = smooth((u - 0.40) / 0.46)                    # the other foot leaves the ground as soon as the leading leg has the weight
        pel = np.array([0.02 * k * sdl * (a - c), -advance * (0.12 * a + 0.88 * b), rise * b - 0.035 * k * math.sin(math.pi * a) * (1 - b) - 0.02 * k * math.sin(math.pi * c)])
        p = {"pelvis_off": pel, "pelvis_R": rx(4.0 + 9.0 * math.sin(math.pi * b)) @ ry(-2.5 * sdl * math.sin(math.pi * a)), "spine": rx(3.0 * math.sin(math.pi * b)),
             "chest": rx(2.0 * math.sin(math.pi * b)), "head": rx(-8.0 * math.sin(math.pi * b) + 10.0 * (1 - a) * (1 - c) * a)}
        lift = lambda t, hgt: hgt * math.sin(math.pi * t) ** 1.2  # noqa: E731
        for e, w in ((lead, a), (other, c)):
            lat = np.cross(H.foot_axis(e)[0], (0.0, 0.0, 1.0))
            pitch = -24.0 * math.sin(math.pi * w)
            if e == other:                                # before it leaves the ground the trailing foot rolls onto its toe
                pre = smooth((u - 0.24) / 0.16) * (1 - w)
                R = rot(lat, -30.0 * pre + pitch)
                kt = J["toe_" + e] - J["ankle_" + e]
                base = J["ankle_" + e] + (kt - rot(lat, -30.0 * pre) @ kt) * (1 - w)
            else:
                R = rot(lat, pitch)
                base = J["ankle_" + e]
            p["leg_" + e] = {"ankle": base + np.array([0.0, -advance * w, rise * w + lift(w, 0.09 * k)]), "R": R}
        for _ in range(3):                               # never further from a planted foot than the leg is long
            need = H.hip_reach([p])
            if need <= 1e-5:
                break
            p["pelvis_off"] = p["pelvis_off"] - np.array([0.0, 0.0, need * 1.03])
        H.solve(p)
        ch = H.last["chest"]
        g = bump(u, 0.12, 0.16, 0.34, 0.22)
        for sd, e in ((1, "l"), (-1, "r")):
            arm = H.arm_down(sd, flex=4.0 + 10.0 * math.sin(math.pi * b) * (1 if e == lead else -1), bend=12.0)
            if e == other:                                # the hand to the door rail
                arm["reach"] = (ch + np.array([sd * 0.24 * k, -0.42 * k, 0.02 * k]), g, np.array([sd * 0.8, 0.6, -0.6]))
            p["arm_" + e] = arm
        out.append(p)
    return out
