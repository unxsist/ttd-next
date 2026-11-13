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
    for s in (0.6, 2.2, 4.2, 5.9):
        o.append(rs.box(-0.94, 0.94, Y(s) - 0.03, Y(s) + 0.03, 0.78, Z_RP - 0.018, NB, 0.006, "stretcher", "stretchers"))
    o.append(rs.box(-0.62, 0.62, Y(1.7), Y(4.7), 0.52, 1.0, NB, 0.03, "well_tank"))
    # ---- the tank: plan outline with rounded rear corners; green walls, black deck
    plan = [(-X_TANK, yf, 0.02), (X_TANK, yf, 0.02), (X_TANK, yr, 0.26), (-X_TANK, yr, 0.26)]
    o.append(rs.plate(plan, Z_DECK - (Z_RP - 0.012), K, "+Z", Z_DECK, name="tank", chamfer=0.006, edge_slot=G, corner_n=8))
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
    for y0, y1 in ((yf + 0.05, ym - 0.03), (ym + 0.03, yr - 0.24)):
        o += rs.both(rs.plate(rs.rect(y0, Z_RP + 0.03, y1, Z_DECK - 0.042), 0.02, G, "+X", X_TANK + 0.004, lines=rs.lining(G), name="side_panel", part="tank_panels", chamfer=0.003))
    o.append(rs.plate(rs.rect(-X_TANK + 0.25, Z_RP + 0.03, X_TANK - 0.25, Z_DECK - 0.042), 0.02, G, "+Y", yr + 0.004, lines=rs.lining(G), name="back_panel", part="tank_panels", chamfer=0.003))
    # ---- coal: heaped at the front, held by a plate across the tank
    o.append(rs.coal_heap(-X_TANK + 0.03, X_TANK - 0.03, yf + 0.03, Y(4.02), Z_DECK - 0.02, 0.50, seed, "coal", lump=0.10, tilt=0.35))
    o.append(rs.box(-X_TANK + 0.02, X_TANK - 0.02, Y(4.0), Y(4.045), Z_DECK - 0.03, Z_DECK + 0.30, K, 0.008, "coal_plate"))
    # ---- on the rear deck: water filler with its lid and handle, two vents
    yw = Y(5.35)
    o.append(rs.revolve([(0, Z_DECK - 0.03), (0.23, Z_DECK - 0.03), (0.23, Z_DECK + 0.10), (0.245, Z_DECK + 0.11), (0.245, Z_DECK + 0.135), (0.20, Z_DECK + 0.165), (0.10, Z_DECK + 0.185), (0, Z_DECK + 0.19)],
                        "Z", (0, yw, 0), 28, K, "water_filler"))
    o.append(rs.tube([(-0.10, yw, Z_DECK + 0.17), (-0.10, yw, Z_DECK + 0.24), (0.10, yw, Z_DECK + 0.24), (0.10, yw, Z_DECK + 0.17)], 0.012, ST, 8, fillet=0.03, name="filler_handle", part="water_filler"))
    for sx in (-1, 1):
        o.append(rs.tube([(sx * 0.80, Y(5.95), Z_DECK - 0.03), (sx * 0.80, Y(5.95), Z_DECK + 0.26), (sx * 0.80, Y(5.83), Z_DECK + 0.30), (sx * 0.80, Y(5.80), Z_DECK + 0.20)], 0.03, "m_copper", 10, fillet=0.05,
                         name="vent", part="vents"))
    # ---- front: coal door and shovelling plate, toolboxes, wooden platform, handbrake, handrails
    o.append(rs.plate(rs.rect(-0.30, Z_RP + 0.03, 0.30, Z_RP + 0.78, 0.03), 0.03, NB, "-Y", yf - 0.006, name="coal_door", chamfer=0.006))
    o.append(rs.box(-0.34, 0.34, yf - 0.24, yf + 0.01, Z_RP + 0.035, Z_RP + 0.06, ST, 0.006, "shovel_plate"))
    o.append(rs.box(-X_RP + 0.03, X_RP - 0.03, Y(0.12), yf + 0.01, Z_RP - 0.005, Z_RP + 0.035, "m_wood", 0.006, "platform"))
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
    o.append(rs.tube([(0.38, yb - 0.02, S.BEAM_Z0 - 0.02), (0.38, yb + 0.06, S.BEAM_Z0 + 0.02), (0.38, yb + 0.06, Z_RP + 0.10), (0.38, yb + 0.13, Z_RP + 0.16), (0.44, yb + 0.15, Z_RP - 0.2),
                      (0.50, yb + 0.07, S.BEAM_Z0 + 0.10)], 0.026, K, 10, fillet=0.06, name="vacuum_pipe"))
    anchors = {"coupler_front": (0, -L / 2, S.COUPLER_Z), "coupler_rear": (0, L / 2, S.COUPLER_Z), "coal": (0, Y(2.4), Z_DECK + 0.45), "water_filler": (0, yw, Z_DECK + 0.2),
               "light_rear": (0, yb - 0.05, Z_RP + 0.2)}
    return o, anchors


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
        rep = kit.report(ID, body_objs, meshes, entries, budget=80000)
    body = rs.finish(body_objs, ID)
    kit.export_vehicle(ID, body, meshes, entries, anchors, L, NOTES, axles=kit.axle_table(entries), dry="noexport" in args, soot=kit.soot_from(-L / 2 - 1.0, z_min=2.3, reach=6.0, amount=0.2))
    scene = [body] + kit.pose(meshes, entries, 20.0)
    kit.review(ID, scene, args, shots=("far", "near"), length=L, hide=list(meshes.values()), rep=rep)


if __name__ == "__main__":
    main()
