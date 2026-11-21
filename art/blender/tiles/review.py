"""Review scenes for the step 1a art: kits laid out on 16 m tiles as the game would place them, rendered from the game
camera (fixed 38 degree tilt, long lens). Pictures go to $TTD_OUT; the small JPGs for build/frames are copied by
hand after looking at them.
"""
import math
import os
import sys

import bpy
import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import track  # noqa: E402

T = C.TILE
TEX = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "2d", "tiles")


def edge_height(h, p):
    """The edge rule: an edge's height is the higher of its two corner points. p is an edge middle in tile units."""
    x, y = p
    if abs(x - round(x)) < 1e-6:          # a vertical edge (x whole, y half)
        X, Y = int(round(x)), int(math.floor(y))
        return max(h(X, Y), h(X, Y + 1))
    X, Y = int(math.floor(x)), int(round(y))
    return max(h(X, Y), h(X + 1, Y))


def turn_kind(d_out, d_next):
    """Half joint for a line heading d_out that continues along d_next: h0, h45_l/_r, h90_l/_r (None: a reversal)."""
    dot = d_out[0] * d_next[0] + d_out[1] * d_next[1]
    cr = d_out[0] * d_next[1] - d_out[1] * d_next[0]
    ang = math.degrees(math.atan2(cr, dot))
    if abs(ang) < 1:
        return "h0"
    if abs(abs(ang) - 45) < 1:
        return "h45_l" if ang > 0 else "h45_r"
    if abs(abs(ang) - 90) < 1:
        return "h90_l" if ang > 0 else "h90_r"
    return None


def layout(lines, h, skip=()):
    """Parts to draw for track lines (lists of edge middles in tile units) over heights h(px, py) in levels.
    Returns [(part id, (x, y, z) metres, yaw radians)]."""
    pieces = []
    for ln in lines:
        for a, b in zip(ln[:-1], ln[1:]):
            pieces.append((tuple(a), tuple(b)))
    key = lambda p: (round(p[0] * 2), round(p[1] * 2))
    ends = {}
    for i, (a, b) in enumerate(pieces):
        ends.setdefault(key(a), []).append((i, 0))
        ends.setdefault(key(b), []).append((i, 1))
    out = []
    skip = {(tuple(map(float, a)), tuple(map(float, b))) for a, b in skip}
    for i, (a, b) in enumerate(pieces):
        if (tuple(map(float, a)), tuple(map(float, b))) in skip:
            continue
        a, b = np.array(a, float), np.array(b, float)
        d = b - a
        ln_t = float(np.linalg.norm(d))
        d /= ln_t
        za, zb = edge_height(h, a) * C.LEVEL, edge_height(h, b) * C.LEVEL
        Lm = ln_t * T
        straight = ln_t > 0.9
        yaw = math.atan2(d[1], d[0])
        s0 = a * T + d * 4.0
        s1 = b * T - d * 4.0
        z0 = za + (zb - za) * 4.0 / Lm
        z1 = zb - (zb - za) * 4.0 / Lm
        if straight:
            core = "core_straight" if za == zb else "core_straight_up"
            if zb < za:
                out.append(("track_" + core, (s1[0], s1[1], z1), yaw + math.pi))
            else:
                out.append(("track_" + core, (s0[0], s0[1], z0), yaw))
        else:
            assert za == zb, f"corner piece on a slope at {a}-{b}"
            out.append(("track_core_diag", (s0[0], s0[1], z0), yaw))
        # the two ends: half joints from the core outward, one per continuation
        for end, P, S, z_core, dz, d_out in ((1, b, s1, z1, zb - z1, d), (0, a, s0, z0, za - z0, -d)):
            conts = []
            for j, e in ends[key(P)]:
                if j == i:
                    continue
                q0, q1 = np.array(pieces[j][0], float), np.array(pieces[j][1], float)
                dn = (q1 - q0) if e == 0 else (q0 - q1)
                dn /= np.linalg.norm(dn)
                k = turn_kind(d_out, dn)
                if k and k not in conts:
                    conts.append(k)
            kinds = conts or ["h0"]
            hyaw = math.atan2(d_out[1], d_out[0])
            for k in kinds:
                if dz > 0.01:
                    k = k + "_up"
                elif dz < -0.01:
                    k = k + "_dn"
                out.append(("track_" + k, (S[0], S[1], z_core), hyaw))
            if not conts:
                out.append(("track_buffer", (S[0], S[1], z_core), hyaw))
    return out


_kit_cache = {}


def kit_object(pid):
    """The part as a mesh datablock (built once), for linked copies."""
    if pid in _kit_cache:
        return _kit_cache[pid]
    name = pid[len("track_"):]
    if name == "buffer":
        g = track.buffer_stop()
    else:
        ramp = dict((n, (k, r)) for n, k, r in track.RAMPS)
        if name in ramp:
            g, _ = track.part(ramp[name][0], rise=ramp[name][1])
        else:
            g, _ = track.part(name)
    ob = g.to_object("_kit_" + pid)
    ob.hide_render = True
    ob.hide_viewport = True
    _kit_cache[pid] = ob.data
    return ob.data


def place(parts, prefix="trk"):
    for n, (pid, loc, yaw) in enumerate(parts):
        ob = bpy.data.objects.new(f"{prefix}_{n}_{pid}", kit_object(pid))
        ob.location = loc
        ob.rotation_euler = (0, 0, yaw)
        bpy.context.scene.collection.objects.link(ob)


def ground_material():
    """The review ground: the GPT grass texture in world metres (4 m a repeat), times the tile tone."""
    m = bpy.data.materials.new("rv_ground")
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    b.inputs["Roughness"].default_value = 0.95
    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (0.25, 0.25, 0.25)
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])
    tx = nt.nodes.new("ShaderNodeTexImage")
    tx.image = bpy.data.images.load(os.path.abspath(os.path.join(TEX, "tex_grass", "tex_grass.png")))
    nt.links.new(mp.outputs["Vector"], tx.inputs["Vector"])
    hsv = nt.nodes.new("ShaderNodeHueSaturation")
    hsv.inputs["Saturation"].default_value = 0.8
    hsv.inputs["Value"].default_value = 0.92
    hsv.inputs["Hue"].default_value = 0.505
    nt.links.new(tx.outputs["Color"], hsv.inputs["Color"])
    vc = nt.nodes.new("ShaderNodeVertexColor")
    vc.layer_name = "Col"
    mul = nt.nodes.new("ShaderNodeMix")
    mul.data_type = "RGBA"
    mul.blend_type = "MULTIPLY"
    mul.inputs["Factor"].default_value = 1.0
    nt.links.new(hsv.outputs["Color"], mul.inputs[6])
    nt.links.new(vc.outputs["Color"], mul.inputs[7])
    nt.links.new(mul.outputs[2], b.inputs["Base Color"])
    return m


def ground(x0, y0, nx, ny, h, omit=()):
    g = C.ground_grid(x0, y0, nx, ny, h, omit=omit)
    return g.to_object("ground")


def track_loop():
    """The kit as a loop with 45-degree bends, a junction, a 90-degree turn, two ramps and two dead ends."""
    h = lambda px, py: 1 if px >= 1 else 0
    loop = [(-2, .5), (-1, .5), (0, .5), (1, .5), (2, .5), (2.5, 1), (2.5, 2), (2.5, 3), (2, 3.5), (1, 3.5), (0, 3.5), (-1, 3.5), (-2, 3.5),
            (-2.5, 3), (-2.5, 2), (-2.5, 1), (-2, .5)]
    spur = [(-1, .5), (-.5, 0), (-.5, -1), (-.5, -2)]
    spur90 = [(-1, 3.5), (-1.5, 4), (-1, 4.5), (0, 4.5), (1, 4.5)]
    parts = layout([loop, spur, spur90], h)
    print("PARTS", len(parts), sorted(set(p[0] for p in parts)))
    place(parts)
    ground(-5, -3, 10, 9, h)
    C.review_world()
    out = os.path.join(C.OUT, "track")
    C.game_camera((0.0 * T, 1.3 * T, 2.0), 10.5 * T, yaw=-30.0)
    C.render_still(os.path.join(out, "loop_wide.jpg"), samples=96)
    C.game_camera((-1.0 * T, 0.5 * T, 2.0), 3.2 * T, yaw=-30.0)
    C.render_still(os.path.join(out, "junction_close.jpg"), samples=96)
    C.game_camera((0.5 * T, 3.8 * T, 4.0), 3.6 * T, yaw=150.0)
    C.render_still(os.path.join(out, "ramp_90_close.jpg"), samples=96)
    C.game_camera((-0.5 * T, -1.6 * T, 1.0), 2.0 * T, yaw=-60.0)
    C.render_still(os.path.join(out, "buffer_close.jpg"), samples=96)
