"""tender_a: the express engine's six-wheel tender. Outside frames with axleboxes and leaf springs, a lined tank with rounded
rear corners and a flared coping, a coal load, water filler, toolboxes, handbrake, handrails and steps.

    tools/buildpc/bl.sh rolling art/blender/rolling/tender_a.py [-- --noexport] [--shots=far,near]

The front coupling plane (s = 0) is the drawbar to loco_express_a; the rear has buffers and a draw hook.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

import numpy as np  # noqa: E402

from lib import shapes  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402
import kit  # noqa: E402
import fit  # noqa: E402
import story  # noqa: E402

ID = "tender_a"
L = 6.90


def Y(s):
    return s - L / 2


D_W = S.WHEEL_DIAMETER["tender"]
R_W = D_W / 2
AXLES = (1.25, 3.20, 5.15)
Z_RP = S.FOOTPLATE_Z
X_RP = 1.25
X_TANK = 1.16
S_T0, S_T1 = 0.75, 6.25          # tank
Z_DECK = 2.50                    # tank top; the coping stands above it
S_BEAM = L - S.BUFFER_CLEAR - S.BUFFER_LENGTH   # rear face of the rear buffer beam
G, K, NB, ST = "m_paint_green", "m_paint_black", "nosnow_black", "nosnow_steel"
KM = "m_paint_black_matt"
AGE = 0.38                       # suggested weathering age: kept with its engine, but nobody polishes a tender
MARKED = {}                      # the pieces the story is written on (tell_story)


def build_body(seed=3):
    o = []
    yf, yr = Y(S_T0), Y(S_T1)
    # ---- footplate, valance, beams
    o.append(rs.box(-X_RP, X_RP, Y(0.10), Y(S_BEAM) + 0.012, Z_RP - 0.04, Z_RP, K, 0.008, "footplate"))
    o += rs.both(rs.plate(rs.rect(Y(0.12), Z_RP - 0.175, Y(S_BEAM - S.BEAM_THICK), Z_RP - 0.03), 0.022, K, "+X", X_RP - 0.004, lines=rs.line_only(K, 0.032), name="valance", line_corner=0.02))
    o.append(rs.plate(rs.rect(-X_RP, S.BEAM_Z0, X_RP, Z_RP - 0.035), S.BEAM_THICK, "m_paint_red", "+Y", Y(S_BEAM), lines=[(0.032, K), (0.044, "m_paint_red")], name="buffer_beam", line_corner=0.03, back_slot=NB))
    pts = [(x, Y(S_BEAM), z) for z in (S.BEAM_Z0 + 0.065, Z_RP - 0.10) for x in np.linspace(-1.12, 1.12, 17) if abs(abs(x) - S.BUFFER_X) > 0.2 and abs(x) > 0.16]
    o.append(rs.studs(pts, (0, 1, 0), 0.013, 0.008, "m_paint_red", "beam_rivets"))
    o.append(rs.box(-1.18, 1.18, Y(0.10), Y(0.21), 0.86, Z_RP - 0.02, NB, 0.008, "drag_beam"))
    # ---- outside frames with horn cheeks, axleboxes and springs
    fr = [(Y(0.21), 0.70, 0.04)]
    for s in AXLES:
        fr += [(Y(s) - 0.36, 0.70, 0.05), (Y(s) - 0.24, 0.42, 0.04), (Y(s) + 0.24, 0.42, 0.04), (Y(s) + 0.36, 0.70, 0.05)]
    fr += [(Y(S_BEAM - 0.08), 0.70, 0.04), (Y(S_BEAM - 0.08), Z_RP - 0.035, 0.0), (Y(0.21), Z_RP - 0.035, 0.0)]
    o += rs.both(rs.plate(fr, 0.03, NB, "+X", 0.955, name="frame", chamfer=0.005))
    for i, s in enumerate(AXLES):
        for q in rs.axlebox(Y(s), R_W, 1.085, f"axlebox{i}", NB, depth=0.15, guard=False, hang_to=Z_RP - 0.02, spring_len=1.0):
            q["part"] = "axleboxes"
            o += rs.both(q)
    pts = fit.row((0.955, Y(0.30), Z_RP - 0.075), (0.955, Y(S_BEAM - 0.16), Z_RP - 0.075), 0.10)
    for s in AXLES:      # the horn cheeks are riveted on
        for dy in (-0.30, 0.30):
            pts += fit.row((0.955, Y(s) + dy, 0.47), (0.955, Y(s) + dy, 0.72), 0.085)
    o += rs.both(fit.rivets(pts, (1, 0, 0), 0.0085, NB, "frame_rivets"))
    # brakes on every wheel: a block behind it, its hanger, a beam across and the pull rods to the handbrake
    for s in AXLES:
        yc = Y(s)
        o += rs.both(rs.plate(rs.arc(yc, R_W, R_W + 0.008, -17, 17, 6) + rs.arc(yc, R_W, R_W + 0.08, 17, -17, 6), 0.10, NB, "+X", 0.80, name="brake_block", part="brakes", chamfer=0.008))
        o += rs.both(rs.bar([(0.75, yc + R_W + 0.045, 0.24), (0.75, yc + R_W + 0.04, Z_RP - 0.03)], 0.028, 0.045, NB, 0.004, "brake_hanger", "brakes", up=(1, 0, 0)))
        o.append(rs.tube([(-0.80, yc + R_W + 0.045, 0.25), (0.80, yc + R_W + 0.045, 0.25)], 0.028, NB, 8, name="brake_beam", part="brakes"))
    for sx in (-1, 1):
        o.append(rs.bar([(sx * 0.30, Y(0.5), 0.25), (sx * 0.30, Y(AXLES[2]) + R_W + 0.045, 0.25)], 0.016, 0.05, NB, 0.003, "brake_pull_rod", "brakes"))
    for s in (0.6, 2.2, 4.2, 5.9):
        o.append(rs.box(-0.94, 0.94, Y(s) - 0.03, Y(s) + 0.03, 0.78, Z_RP - 0.018, NB, 0.006, "stretcher", "stretchers"))
    o.append(rs.box(-0.62, 0.62, Y(1.7), Y(4.7), 0.52, 1.0, NB, 0.03, "well_tank"))
    # ---- the tank: plan outline with rounded rear corners; green walls, black deck
    plan = [(-X_TANK, yf, 0.02), (X_TANK, yf, 0.02), (X_TANK, yr, 0.26), (-X_TANK, yr, 0.26)]
    o.append(rs.plate(plan, Z_DECK - (Z_RP - 0.012), KM, "+Z", Z_DECK, name="tank", chamfer=0.006, edge_slot=G, corner_n=8))
    # the coping: a flared rave all round the top
    path = [(q[0], q[1], Z_DECK - 0.03) for q in rs._round(plan, 8, lambda r: r)]
    sec = [(0.0, 0.0), (0.024, 0.0), (0.024, 0.135), (0.004, 0.19), (-0.045, 0.196), (-0.052, 0.176), (-0.012, 0.165), (0.0, 0.105)]
    rs.material(G)
    cop = shapes.sweep(sec, path, name="coping", mat=G, part="coping", closed_path=True, up=(0, 0, 1))
    rs.recalc(cop)
    rs.sharp(cop, 40.0)
    o.append(cop)
    # lined panels: two on each side, one on the back; they stand 4 mm proud like beaded panels
    ym = (yf + (yr - 0.26)) / 2
    panels = []
    rv = []
    for k, (y0, y1) in enumerate(((yf + 0.05, ym - 0.03), (ym + 0.03, yr - 0.24))):
        p = rs.plate(rs.rect(y0, Z_RP + 0.03, y1, Z_DECK - 0.042), 0.02, G, "+X", X_TANK + 0.004, lines=rs.lining(G), name="side_panel", part="tank_panels", chamfer=0.003, grid=0.10)
        if k == 1:      # where the water comes over when she is filled: fine enough for the stains
            fit.refine(p, (0, Y(4.55), 0), (2, y1, 4), 0.016, axes=(1,))
        fit.wave_plate(p, 0, 0.0022, seed=21 + k)
        if k == 0:
            fit.dent(p, (X_TANK + 0.004, y0 + 0.9, Z_RP + 0.42), 0.26, -0.012, (1, 0, 0))     # a coaling stage caught her once
        pair = rs.both(p)
        o += pair
        panels += pair
        # the tank's rivets: a row along the top and bottom of each sheet and up both its ends, outside the lining
        pts = (fit.row((X_TANK + 0.004, y0 + 0.03, Z_RP + 0.055), (X_TANK + 0.004, y1 - 0.03, Z_RP + 0.055), 0.07) + fit.row((X_TANK + 0.004, y0 + 0.03, Z_DECK - 0.066), (X_TANK + 0.004, y1 - 0.03, Z_DECK - 0.066), 0.07)
               + fit.row((X_TANK + 0.004, y0 + 0.027, Z_RP + 0.09), (X_TANK + 0.004, y0 + 0.027, Z_DECK - 0.10), 0.07) + fit.row((X_TANK + 0.004, y1 - 0.027, Z_RP + 0.09), (X_TANK + 0.004, y1 - 0.027, Z_DECK - 0.10), 0.07))
        r_ = fit.rivets(pts, (1, 0, 0), 0.0065, G, "tank_rivets")
        fit.wave_plate(r_, 0, 0.0022, seed=21 + k)
        o += rs.both(r_)
    back = rs.plate(rs.rect(-X_TANK + 0.25, Z_RP + 0.03, X_TANK - 0.25, Z_DECK - 0.042), 0.02, G, "+Y", yr + 0.004, lines=rs.lining(G), name="back_panel", part="tank_panels", chamfer=0.003, grid=0.10)
    fit.refine(back, (-0.75, 0, 0), (0.75, 9, 4), 0.016, axes=(0,))
    fit.wave_plate(back, 1, 0.002, seed=27)
    o.append(back)
    xb = X_TANK - 0.25
    pts = (fit.row((-xb + 0.03, yr + 0.004, Z_RP + 0.055), (xb - 0.03, yr + 0.004, Z_RP + 0.055), 0.07) + fit.row((-xb + 0.03, yr + 0.004, Z_DECK - 0.066), (xb - 0.03, yr + 0.004, Z_DECK - 0.066), 0.07))
    o.append(fit.rivets(pts, (0, 1, 0), 0.0065, G, "tank_rivets_back", "tank_rivets"))
    MARKED["panels"], MARKED["back"] = panels, back
    # ---- coal: heaped at the front, held by a plate across the tank
    o.append(fit.coal_load(-X_TANK + 0.03, X_TANK - 0.03, yf + 0.03, Y(4.02), Z_DECK - 0.02, 0.46, seed, "coal", tilt=0.35, edge_drop=0.10))
    o.append(rs.box(-X_TANK + 0.02, X_TANK - 0.02, Y(4.0), Y(4.045), Z_DECK - 0.03, Z_DECK + 0.30, KM, 0.008, "coal_plate"))
    # what has rolled off: lumps and slack on the rear deck, on the shovelling plate and the footplate
    o.append(fit.spill(-0.95, 0.95, Y(4.06), Y(4.75), Z_DECK, 46, seed=seed + 1, size=(0.012, 0.06), name="deck_coal", heap=False))
    o.append(fit.spill(-0.9, 0.9, Y(0.14), yf - 0.01, Z_RP + 0.036, 40, seed=seed + 2, size=(0.012, 0.055), name="platform_coal", part="deck_coal"))
    # the fire irons lie along the left of the coal: rake, pricker and slice, each with its ring handle
    for i, (ln_, dz) in enumerate(((2.9, 0.0), (2.6, 0.012), (2.75, 0.02))):
        x = -X_TANK + 0.11 + 0.055 * i
        y0_ = yf + 0.12 + 0.07 * i
        o.append(rs.tube([(x, y0_, Z_DECK + 0.19 + dz), (x + 0.01, y0_ + ln_ * 0.5, Z_DECK + 0.20 + dz), (x, y0_ + ln_, Z_DECK + 0.185 + dz)], 0.011, ST, 6, name="fire_iron", part="fire_irons"))
        ring_ = [(x + 0.05 * math.cos(t), y0_ - 0.05 + 0.05 * math.sin(t), Z_DECK + 0.19 + dz) for t in np.linspace(0, 2 * math.pi, 10, endpoint=False)]
        o.append(rs.tube(ring_, 0.009, ST, 6, name="fire_iron_ring", part="fire_irons", closed=True))
        o.append(rs.box(x - 0.012, x + 0.012, y0_ + ln_ - 0.01, y0_ + ln_ + 0.16, Z_DECK + 0.17 + dz, Z_DECK + 0.20 + dz, ST, 0.004, "fire_iron_blade", "fire_irons") if i != 1 else
                 rs.tube([(x, y0_ + ln_, Z_DECK + 0.185 + dz), (x + 0.06, y0_ + ln_ + 0.03, Z_DECK + 0.185 + dz)], 0.011, ST, 6, name="fire_iron_hook", part="fire_irons"))
    # ---- on the rear deck: water filler with its lid and handle, two vents
    yw = Y(5.35)
    o.append(rs.revolve([(0, Z_DECK - 0.03), (0.23, Z_DECK - 0.03), (0.23, Z_DECK + 0.10), (0.245, Z_DECK + 0.11), (0.245, Z_DECK + 0.135), (0.20, Z_DECK + 0.165), (0.10, Z_DECK + 0.185), (0, Z_DECK + 0.19)],
                        "Z", (0, yw, 0), 28, K, "water_filler"))
    o.append(fit.rivets(fit.ring((0, yw, Z_DECK + 0.001), 0.28, 14, "Z")[0], (0, 0, 1), 0.008, KM, "filler_rivets", "water_filler"))
    o.append(rs.tube([(-0.10, yw, Z_DECK + 0.17), (-0.10, yw, Z_DECK + 0.24), (0.10, yw, Z_DECK + 0.24), (0.10, yw, Z_DECK + 0.17)], 0.012, ST, 8, fillet=0.03, name="filler_handle", part="water_filler"))
    for sx in (-1, 1):
        o.append(rs.tube([(sx * 0.80, Y(5.95), Z_DECK - 0.03), (sx * 0.80, Y(5.95), Z_DECK + 0.26), (sx * 0.80, Y(5.83), Z_DECK + 0.30), (sx * 0.80, Y(5.80), Z_DECK + 0.20)], 0.03, "m_copper", 10, fillet=0.05,
                         name="vent", part="vents"))
    # ---- front: coal door and shovelling plate, toolboxes, wooden platform, handbrake, handrails
    o.append(rs.plate(rs.rect(-0.30, Z_RP + 0.03, 0.30, Z_RP + 0.78, 0.03), 0.03, NB, "-Y", yf - 0.006, name="coal_door", chamfer=0.006))
    o.append(rs.box(-0.34, 0.34, yf - 0.24, yf + 0.01, Z_RP + 0.035, Z_RP + 0.06, ST, 0.006, "shovel_plate"))
    o.append(rs.box(-X_RP + 0.03, X_RP - 0.03, Y(0.12), yf + 0.01, Z_RP - 0.005, Z_RP + 0.035, "m_wood_dark", 0.006, "platform"))
    for q in (rs.box(0.56, 1.12, Y(0.36), yf + 0.01, Z_RP + 0.03, Z_RP + 0.42, G, 0.012, "toolbox", "toolboxes"), rs.box(0.54, 1.14, Y(0.34), yf + 0.01, Z_RP + 0.415, Z_RP + 0.45, K, 0.008, "toolbox_lid", "toolboxes"),
              rs.box(0.80, 0.88, Y(0.33), Y(0.35), Z_RP + 0.33, Z_RP + 0.44, "m_brass", 0.004, "toolbox_hasp", "toolboxes", frame="-Y")):
        o += rs.both(q)
    o.append(rs.revolve([(0, Z_RP + 0.03), (0.07, Z_RP + 0.03), (0.07, Z_RP + 0.06), (0.035, Z_RP + 0.08), (0.03, Z_RP + 0.92), (0.045, Z_RP + 0.94), (0.045, Z_RP + 0.97), (0, Z_RP + 0.97)], "Z", (-0.42, Y(0.50), 0), 14, ST, "handbrake"))
    o.append(rs.tube([(-0.42, Y(0.50), Z_RP + 0.96), (-0.42, Y(0.50), Z_RP + 1.02), (-0.26, Y(0.50), Z_RP + 1.02), (-0.26, Y(0.50), Z_RP + 1.12)], 0.016, ST, 8, fillet=0.03, name="handbrake_handle", part="handbrake"))
    hr = rs.tube([(X_TANK - 0.02, yf + 0.07, Z_RP + 0.22), (X_TANK + 0.05, yf + 0.07, Z_RP + 0.22), (X_TANK + 0.05, yf + 0.07, Z_DECK + 0.02), (X_TANK - 0.02, yf + 0.07, Z_DECK + 0.02)], S.HANDRAIL_R, ST, 10, fillet=0.035,
                 name="handrail_front", part="handrails")
    o += rs.both(hr)
    hr2 = rs.tube([(X_TANK - 0.02, yr - 0.30, Z_RP + 0.22), (X_TANK + 0.045, yr - 0.30, Z_RP + 0.22), (X_TANK + 0.045, yr - 0.30, Z_DECK - 0.10), (X_TANK - 0.02, yr - 0.30, Z_DECK - 0.10)], S.HANDRAIL_R, ST, 10, fillet=0.035,
                  name="handrail_rear", part="handrails")
    o += rs.both(hr2)
    # ---- steps front and rear, both sides
    for nm, s0, s1 in (("steps_front", 0.16, 0.54), ("steps_rear", S_BEAM - 0.52, S_BEAM - 0.14)):
        for q in rs.steps(Y(s0), Y(s1), X_RP - 0.03, Z_RP - 0.03, name=nm):
            o += rs.both(q)
    # ---- rear end: buffers, hook, lamp iron, vacuum pipe
    for q in rs.buffer(L / 2 - S.BUFFER_CLEAR, 1, name="buffer_rear"):
        o += rs.both(q)
    o += rs.draw_hook(L / 2, 1, name="hook_rear")
    yb = Y(S_BEAM)
    o.append(rs.bar([(0.0, yb - 0.05, Z_RP - 0.01), (0.0, yb - 0.05, Z_RP + 0.13)], 0.045, 0.012, K, 0.003, "lamp_iron", "lamp_irons", up=(1, 0, 0)))
    o.append(rs.tube([(0.38, yb - 0.02, S.BEAM_Z0 - 0.02), (0.38, yb + 0.06, S.BEAM_Z0 + 0.02), (0.38, yb + 0.06, Z_RP + 0.13), (0.38, yb + 0.12, Z_RP + 0.18)], 0.024, K, 10, fillet=0.05, name="vacuum_pipe"))
    o += fit.hose((0.38, yb + 0.12, Z_RP + 0.18), (0.54, yb + 0.045, S.BEAM_Z0 + 0.13), 0.26, 0.031, 1, "vacuum_hose")
    o.append(rs.box(0.48, 0.60, yb - 0.005, yb + 0.06, S.BEAM_Z0 + 0.09, S.BEAM_Z0 + 0.17, NB, 0.008, "vacuum_dummy", "vacuum_hose", frame="+Y"))
    o += fit.screw_coupling(L / 2 - S.HOOK_REACH, S.COUPLER_Z - 0.038, 1, "coupling")
    anchors = {"coupler_front": (0, -L / 2, S.COUPLER_Z), "coupler_rear": (0, L / 2, S.COUPLER_Z), "coal": (0, Y(2.4), Z_DECK + 0.45), "water_filler": (0, yw, Z_DECK + 0.2),
               "light_rear": (0, yb - 0.05, Z_RP + 0.2),
               "soot_front": (0, yf + 0.3, Z_DECK + 0.7)}       # weathering: the engine's smoke and the coal dust settle on the front half
    return o, anchors


def tell_story(objs):
    """Water over the coping when she is filled, dried in runs down the rear of the sides and the back; coal dust in front."""
    lime = (0.60, 0.585, 0.54)
    damp = (0.50, 0.52, 0.47)
    zt = Z_DECK - 0.04
    yr = Y(S_T1)
    for k, p in enumerate(MARKED.get("panels", [])):
        sg = 1 if k % 2 == 0 else -1
        if k < 2:       # the front panels: coal dust from the coal space, heaviest at the top
            story.mark(p, story.wash(zt, Z_RP + 0.3, "soot", 1.6, seed=k, strength=0.55, sign=sg), (0.30, 0.30, 0.30))
            continue
        story.mark(p, story.wash(zt, Z_RP + 0.05, "water_stain", 1.4, seed=k, strength=0.75, sign=sg), damp)
        for j, (s_, ln_, wd) in enumerate(((5.02, 0.75, 0.014), (5.22, 1.0, 0.022), (5.38, 0.55, 0.012), (5.55, 0.9, 0.018), (5.80, 0.65, 0.014))):
            story.mark(p, story.run_down_flat(Y(s_) + 0.02 * k, zt, ln_ * 1.1, wd * 2.5, 0.06, seed=j + 3 * k, strength=0.8, sign=sg), damp)
            story.deposit(p, story.run_down_flat(Y(s_) + 0.02 * k, zt, ln_ * 0.8, wd * 1.5, 0.035, seed=j + 3 * k, strength=0.75, sign=sg), (0.40, 0.40, 0.37), thr=0.25)
    back = MARKED.get("back")
    if back:
        story.mark(back, story.wash(zt, Z_RP + 0.05, "water_stain", 1.4, seed=5, strength=0.8, lateral=0), damp)
        for j, (x_, ln_, wd) in enumerate(((-0.52, 0.6, 0.014), (-0.2, 1.0, 0.024), (0.05, 0.7, 0.016), (0.33, 0.95, 0.02), (0.6, 0.5, 0.012))):
            story.mark(back, story.run_down_flat(x_, zt, ln_ * 1.1, wd * 2.5, 0.06, seed=j + 9, strength=0.8, lateral=0), damp)
            story.deposit(back, story.run_down_flat(x_, zt, ln_ * 0.8, wd * 1.5, 0.035, seed=j + 9, strength=0.75, lateral=0), (0.40, 0.40, 0.37), thr=0.25)
    by = {}
    for o in objs:
        by.setdefault(o.name, o)
    for nm in ("platform", "toolbox_lid", "toolbox_lid_m", "shovel_plate"):
        if by.get(nm):
            story.mark(by[nm], lambda P, N: 0.65 * np.ones(len(P)), (0.35, 0.35, 0.35))


def build_parts():
    mid = f"{ID}_wheelset"
    meshes = {mid: rs.finish([rs.wheelset(D_W, S.WHEEL_SPOKES["tender"], mid, "nosnow_wheel_green")], mid)}
    entries = [{"mesh": mid, "kind": "wheelset", "at": [0, Y(s), R_W], "radius": R_W} for s in AXLES]
    return meshes, entries


NOTES = ("Six-wheel tender for loco_express_a (the id follows the task plan; the contract's kind prefixes have no 'tender_'). The front coupling plane is the drawbar: couple it to the engine's coupler_rear. "
         "One wheelset mesh, used three times. Flat PBR factors per slot (material_params), no textures, no vertex colours. left = -X, right = +X.")


def main():
    args = kit.args()
    rs.init()
    body_objs, anchors = build_body()
    meshes, entries = build_parts()
    rep = None
    if "noreport" not in args:
        rep = kit.report(ID, body_objs, meshes, entries, budget=150000)      # the contract has no tender line; this one is half of the hero
    tell_story(body_objs)
    story.oil_running_gear(meshes, R_W)
    body = rs.finish(body_objs, ID)
    kit.export_vehicle(ID, body, meshes, entries, anchors, L, NOTES, axles=kit.axle_table(entries), dry="noexport" in args, soot=kit.soot_from(-L / 2 - 1.0, z_min=2.3, reach=6.0, amount=0.2), age=AGE,
                       mask_size=2048)
    for o_ in [body] + list(meshes.values()):
        o_.hide_render = True
    if "noexport" not in args:
        import stage
        stage.review(ID, args, shots=("far", "near"), targets={"near": (-0.3, 0.3, 1.7), "macro": (-1.0, 1.6, 1.9)}, angle=20.0)


if __name__ == "__main__":
    main()
