"""Review stages: whole airports of three eras with their aircraft, from the game camera.

    tools/buildpc/bl.sh aircraft art/blender/aircraft/ac_stage.py --scene=1965 [--samples=64] [--shots=far,mid,near]

Everything is built fresh in this one process from the same builders as the exports (no glTF round trip), weathered the same
way (story, occlusion, surfaces), and placed with linked copies. The airport stands on airfield grass; the runway runs along Y.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import ac_kit as K  # noqa: E402
import ac_types as T  # noqa: E402
import ap_buildings as AB  # noqa: E402
import ap_kit as AK  # noqa: E402
import ap_pieces as AP  # noqa: E402
import ap_props as APR  # noqa: E402
import rs  # noqa: E402
from lib import shapes  # noqa: E402

TILE = 8.0


def args():
    a = {}
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for s in argv:
        if s.startswith("--"):
            k, _, v = s[2:].partition("=")
            a[k] = v if v else True
    return a


class Stage:
    def __init__(self):
        self.lib = {}       # name -> list of source objects (hidden), placed by linked copies
        self.placed = []

    def put(self, key, x, y, rot=0.0, z=0.0, pitch=0.0, bank=0.0):
        M = Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(rot), 4, "Z") @ Matrix.Rotation(math.radians(-pitch), 4, "X") @ \
            Matrix.Rotation(math.radians(bank), 4, "Y")
        for src in self.lib[key]:
            d = src.copy()
            bpy.context.scene.collection.objects.link(d)
            d.matrix_world = M @ src.matrix_world
            d.hide_render = False
            self.placed.append(d)

    def add(self, key, objs):
        for o in objs:
            o.hide_render = True
            if o.type == "MESH" and "Color" not in o.data.color_attributes:
                rs.white_vertex_colour(o)        # the review materials multiply by it: without one a mesh renders black
        self.lib[key] = objs


def aircraft(st, aid):
    import ac_build
    import ac_export
    B = T.TYPES[aid](aid)
    body, parts = ac_build.assemble(B)
    ac_export.finish(B, body, parts, {"noexport": True, "ao": 16})
    objs = [body] + [o for o, _, e in parts.values() if o and e["kind"] not in ("rotor_disc",)]
    for o, _, e in parts.values():
        if "_review_copy" in e and e["kind"] != "rotor_disc":
            objs.append(bpy.data.objects[e["_review_copy"]])
    for o, _, e in parts.values():
        if o and e["kind"] == "rotor_disc":
            o.hide_render = True
    st.add(aid, objs)
    gear = {o.name for o, _, e in parts.values() if o and e["kind"] == "gear"}
    st.lib[aid + "_flight"] = [o for o in objs if o.name not in gear]      # gear retracted (hidden), as the engine does


def building(st, bid):
    out, parts, anchors, tiles, notes = AB.make(bid)
    body = rs.join([o for o in out if o is not None], bid, "building")
    objs = [body]
    joined = {}
    for mid, (pobjs, pv, e) in parts.items():
        if pobjs:
            joined[mid] = (rs.join(pobjs, mid, e["kind"]), Vector(pv), e)
    bridges = []
    for o, _, _ in joined.values():
        rs.white_vertex_colour(o)
    for mid, (pobjs, pv, e) in parts.items():
        src = joined.get(e.get("mesh", mid))
        if src is None:
            continue
        ob, spv, se = src
        if not pobjs:
            ob = shapes.duplicate(ob, mid.replace("#", "_"))
            rs.xf(ob, Matrix.Translation(Vector(pv) - spv))
        if e["kind"] == "jet_bridge":
            cab, cpv, _ = joined[mid.split("#")[0] + "_cab"]
            cab = shapes.duplicate(cab, mid.replace("#", "_") + "_cab")
            rs.xf(cab, Matrix.Translation(Vector(pv) - spv))
            bridges.append((ob, cab, Vector(pv), e))
            continue
        if e["kind"] == "jet_bridge_cab":
            ob.hide_render = True
            continue
        objs.append(ob)
    st.add(bid, objs)
    st.bridges = getattr(st, "bridges", {})
    st.bridges[bid] = bridges
    for ob, cab, pv, e in bridges:
        ob.hide_render = True
        cab.hide_render = True
    st.anchors = getattr(st, "anchors", {})
    st.anchors[bid] = anchors


def dock(st, bid, place, k, door_world):
    """Poses bridge k of a placed terminal so its cab's bumper meets door_world (the sill on the fuselage side)."""
    x, y, rot = place
    M = Matrix.Translation((x, y, 0.0)) @ Matrix.Rotation(math.radians(rot), 4, "Z")
    ob, cab, pv, e = st.bridges[bid][k]
    P = M @ pv
    rest = (M.to_3x3() @ Vector((0, -1, 0))).normalized()
    v = Vector((door_world[0] - P.x, door_world[1] - P.y, 0.0))
    d = v.length
    yaw = math.atan2(rest.x * v.y - rest.y * v.x, rest.dot(v))
    pitch = math.atan2(door_world[2] - P.z, d)
    lo, hi = e["reach_m"]
    slide = min(max(d - lo, 0.0), hi - lo)
    side = Matrix.Rotation(yaw, 4, "Z") @ Matrix.Rotation(-pitch, 4, Vector((1, 0, 0)))
    pose = M @ Matrix.Translation(pv) @ side @ Matrix.Translation(-pv)
    for o, extra in ((ob, Matrix.Identity(4)), (cab, Matrix.Translation((0.0, -slide, 0.0)))):
        dcp = o.copy()
        bpy.context.scene.collection.objects.link(dcp)
        dcp.matrix_world = pose @ extra
        dcp.hide_render = False
        st.placed.append(dcp)
    print(f"dock {bid}[{k}]: distance {d:.1f} m, yaw {math.degrees(yaw):.0f}, pitch {math.degrees(pitch):.1f}, slide {slide:.1f}")


def undocked(st, bid, place, k):
    x, y, rot = place
    M = Matrix.Translation((x, y, 0.0)) @ Matrix.Rotation(math.radians(rot), 4, "Z")
    ob, cab, pv, e = st.bridges[bid][k]
    for o in (ob, cab):
        dcp = o.copy()
        bpy.context.scene.collection.objects.link(dcp)
        dcp.matrix_world = M
        dcp.hide_render = False
        st.placed.append(dcp)


def piece(st, pid):
    if pid.startswith("airport_rwy_"):
        _, _, surface, role = pid.split("_", 3)
        r = "mid" if role == "plain" else role
        ob, _, _ = AP.runway_piece(surface, r)
        AP.story_piece(ob, "runway", r, AP.SURF[surface][1])
    elif pid.startswith("airport_taxi_"):
        ob = AP.taxi_piece(pid.split("_")[-1])
        AP.story_piece(ob, "taxi")
    else:
        if pid == "airport_apron":                # the plain tile and its three variants, as exported
            for i, v in enumerate(AP.VARIANTS):
                ob = AP.apron_piece("plain", v)
                AP.story_piece(ob, "apron", seed=0.31 * i)
                st.add("airport_apron" + v, [ob])
            return
        n = int(pid.rsplit("_", 1)[1]) if pid[-2:].isdigit() else None
        ob = AP.apron_piece("stand", "_b" if n and n % 2 else "", number=n)
        AP.story_piece(ob, "apron", seed=0.13 * (n or 0))
    st.add(pid, [ob])


def apron(st, x, y):
    k = int(abs(x * 7.0 + y * 13.0) / 8.0) % 4
    st.put("airport_apron" + list(AP.VARIANTS)[k], x, y)


def props(st):
    for pid, fn in APR.PROPS.items():
        out, anchors, notes = fn()
        st.add(pid, [rs.join([o for o in out if o is not None], pid, "prop")])


def service(st, x, y, rot, door, length, sill=1.6, fuel_at=None, stairs=True):
    """Ground vehicles round an aircraft parked at (x, y) turned rot: a stair truck at the front left door, a tug with three
    carts by the rear hold, chocks at the nose wheel, a fuel bowser under the right wing."""
    R = Matrix.Rotation(math.radians(rot), 3, "Z")

    def at(lx, ly):
        v = R @ Vector((lx, ly, 0.0))
        return x + v.x, y + v.y
    key = "prop_air_stairs_b" if sill < 2.6 else "prop_air_stairs_a"
    dx, dy = door
    px, py = at(dx - 3.3, dy)                     # the truck stands off the left side, square to it, platform to the door
    if stairs:
        st.put(key, px, py, rot + 90.0)
    tx, ty = at(-4.5, length * 0.28)
    st.put("prop_air_tug_a", tx, ty, rot + 180.0 - 15.0)
    for k in range(3):
        cx, cy = at(-4.7 - 0.6 * k, length * 0.28 + 3.0 + k * 3.2)
        st.put("prop_air_cart_a", cx, cy, rot + 180.0 - 15.0 + 6 * k)
    if fuel_at:
        fx, fy = at(*fuel_at)
        st.put("prop_air_fuel_a", fx, fy, rot + 8.0)


def runway(st, surface, x, y0, n, plain=False):
    """n tiles of runway from y0 northward, ends at both ends, markings in the spec's order."""
    if surface == "grass":
        seq = ["threshold"] + ["plain"] * (n - 2) + ["threshold"]
        for i, r in enumerate(seq):
            st.put(f"airport_rwy_grass_{r}", x, y0 + (i + 0.5) * TILE, 180.0 if i == n - 1 else 0.0)
        return
    head = ["end", "end", "threshold", "threshold", "tdz", "tdz", "tdz", "aim", "aim", "tdz", "tdz", "tdz"]
    mid = n - 2 * len(head)
    roles = head + [("mid" if k % 2 == 0 else "gap") for k in range(mid)] + head[::-1]
    for i, r in enumerate(roles):
        st.put(f"airport_rwy_{surface}_{r}", x, y0 + (i + 0.5) * TILE, 180.0 if i >= len(head) + mid else 0.0)


def grass(size=1400.0):
    import ac_export
    return ac_export.meadow_ground(size)


def scene_1965(st, a):
    for aid in ("aircraft_1966_jet_a", "aircraft_1953_turboprop_a"):
        aircraft(st, aid)
    for bid in ("terminal_1960_a", "tower_1960_a", "hangar_1960_a", "airport_windsock_a", "airport_approach_light_a"):
        building(st, bid)
    props(st)
    for pid in ("airport_rwy_jet_end", "airport_rwy_jet_threshold", "airport_rwy_jet_tdz", "airport_rwy_jet_aim", "airport_rwy_jet_mid", "airport_rwy_jet_gap",
                "airport_taxi_straight", "airport_taxi_corner", "airport_taxi_hold", "airport_taxi_tee", "airport_apron", "airport_apron_stand_01", "airport_apron_stand_02", "airport_apron_stand_03", "airport_apron_stand_04"):
        piece(st, pid)
    runway(st, "jet", 0.0, -220.0, 56)
    # parallel taxiway at x = 48, linked to the runway at both ends of the apron
    for y in range(-11, 9):
        st.put("airport_taxi_straight", 44.0, y * TILE + 4.0)
    for yl in (-12, 9):
        y = yl * TILE + 4.0
        st.put("airport_taxi_hold", 28.0, y, -90.0)
        st.put("airport_taxi_straight", 36.0, y, 90.0)
        st.put("airport_taxi_corner", 44.0, y, 180.0 if yl < 0 else -90.0)
    # apron and stands between the taxiway and the terminal
    for ix in range(6, 14):
        for iy in range(-6, 6):
            x, y = ix * TILE + 4.0, iy * TILE + 4.0
            if ix == 11 and iy in (-5, -2, 1, 4):
                st.put(f"airport_apron_stand_{(-5, -2, 1, 4).index(iy) + 1:02d}", x, y, 90.0)
            else:
                apron(st, x, y)
    st.put("terminal_1960_a", 112.0 + 7.0, 0.0, -90.0)
    st.put("tower_1960_a", 112.0, -64.0, 0.0)
    st.put("hangar_1960_a", 72.0, -80.0, 0.0)
    st.put("airport_windsock_a", 30.0, 80.0, 35.0)
    # aircraft: two at the stands (nose to the terminal), one taxiing, one lined up on the runway
    st.put("aircraft_1966_jet_a", 92.0 - 16.0, -5 * TILE + 4.0, 90.0)
    st.put("aircraft_1953_turboprop_a", 92.0 - 14.0, 1 * TILE + 4.0, 90.0)
    service(st, 92.0 - 16.0, -5 * TILE + 4.0, 90.0, (-1.7, -12.1), 33.0, 1.55, fuel_at=(7.5, 1.0))
    service(st, 92.0 - 14.0, 1 * TILE + 4.0, 90.0, (-1.6, -12.2), 33.0, 1.7, fuel_at=(9.0, 2.5))
    for y in (-44.0, -4.0, 36.0):                     # floodlights along the apron's taxiway edge, aimed at the stands
        st.put("prop_air_floodlight_a", 50.0, y, -90.0)
    for k in range(9):                                # the airside fence behind the terminal's flanks and lamps on the landside road
        st.put("prop_air_fence_a", 112.0 + 2.0, 50.0 + 4.0 * k, 90.0)
        st.put("prop_air_fence_a", 112.0 + 2.0, -50.0 - 4.0 * k, 90.0)
    for y in (-16.0, 0.0, 16.0):
        st.put("prop_air_lamp_a", 130.0, y, 90.0)
    for k in range(6):
        st.put("airport_approach_light_a", 0.0, -220.0 - 12.0 - 30.0 * k, 0.0)
        st.put("airport_approach_light_a", 0.0, 228.0 + 12.0 + 30.0 * k, 180.0)
    st.put("aircraft_1966_jet_a", 44.0, 30.0, 180.0)
    st.put("aircraft_1953_turboprop_a", 0.0, -100.0, 180.0)
    st.put("aircraft_1966_jet_a_flight", -6.0, 150.0, 186.0, z=38.0, pitch=8.0, bank=-6.0)
    return {"far": (60.0, -10.0, 0.0), "mid": (76.0, -30.0, 0.0), "near": (88.0, -38.0, 2.5), "air": (-6.0, 150.0, 30.0), "dist": {"far": 700.0, "mid": 260.0}}


def scene_1925(st, a):
    for aid in ("aircraft_1922_biplane_a", "aircraft_1934_twin_a"):
        aircraft(st, aid)
    for bid in ("airport_shed_1920_a", "hangar_1920_a", "airport_windsock_a"):
        building(st, bid)
    props(st)
    for pid in ("airport_rwy_grass_threshold", "airport_rwy_grass_plain"):
        piece(st, pid)
    runway(st, "grass", 0.0, -192.0, 48)
    st.put("airport_shed_1920_a", 34.0, -4.0, -90.0)
    st.put("hangar_1920_a", 38.0, 18.0, -90.0)
    st.put("airport_windsock_a", 24.0, -40.0, 25.0)
    st.put("prop_air_pump_1920_a", 30.0, 9.0, -90.0)
    st.put("aircraft_1922_biplane_a", 39.5, 18.0, -90.0)          # a second one in the hangar's open half, nose out
    st.put("prop_air_chocks_a", 21.0, 4.6, -70.0)
    for k in range(10):                               # boundary cones along both edges of the strip
        for x in (-14.5, 14.5):
            st.put("prop_air_marker_a", x, -180.0 + 40.0 * k, 0.0)
    st.put("aircraft_1922_biplane_a", 22.0, 6.0, -70.0)
    st.put("aircraft_1934_twin_a", 18.0, -18.0, -100.0)
    st.put("aircraft_1922_biplane_a", 0.0, -150.0, 180.0)
    st.put("aircraft_1934_twin_a_flight", 4.0, 120.0, 182.0, z=26.0, pitch=0.0, bank=8.0)
    return {"far": (20.0, -10.0, 0.0), "mid": (24.0, -2.0, 0.0), "near": (22.0, 4.0, 1.5), "air": (4.0, 120.0, 22.0), "dist": {"far": 420.0, "mid": 180.0}}


def scene_2005(st, a):
    for aid in ("aircraft_1994_widebody_a", "aircraft_1966_jet_a", "aircraft_2042_clean_a"):
        aircraft(st, aid)
    for bid in ("terminal_2000_a", "tower_2000_a", "hangar_2000_a", "airport_approach_light_a"):
        building(st, bid)
    props(st)
    for pid in ("airport_rwy_jet_end", "airport_rwy_jet_threshold", "airport_rwy_jet_tdz", "airport_rwy_jet_aim", "airport_rwy_jet_mid", "airport_rwy_jet_gap",
                "airport_taxi_straight", "airport_taxi_corner", "airport_taxi_hold", "airport_apron", "airport_apron_stand_01", "airport_apron_stand_02", "airport_apron_stand_03", "airport_apron_stand_04"):
        piece(st, pid)
    runway(st, "jet", 0.0, -260.0, 66)
    for y in range(-14, 12):
        st.put("airport_taxi_straight", 52.0, y * TILE + 4.0)
    for yl in (-15, 12):
        y = yl * TILE + 4.0
        st.put("airport_taxi_hold", 28.0, y, -90.0)
        st.put("airport_taxi_straight", 36.0, y, 90.0)
        st.put("airport_taxi_straight", 44.0, y, 90.0)
        st.put("airport_taxi_corner", 52.0, y, 180.0 if yl < 0 else -90.0)
    for ix in range(7, 17):
        for iy in range(-8, 8):
            apron(st, ix * TILE + 4.0, iy * TILE + 4.0)
    st.put("terminal_2000_a", 148.0, 0.0, -90.0)
    # the widebody nose-in at the gate: placed so its forward left door is where the bridge reaches, 17 m out at 35 degrees
    tp = (148.0, 0.0, -90.0)
    M = Matrix.Translation((tp[0], tp[1], 0.0)) @ Matrix.Rotation(math.radians(tp[2]), 4, "Z")
    ks = sorted(range(len(st.bridges["terminal_2000_a"])), key=lambda k: (M @ st.bridges["terminal_2000_a"][k][2]).y)
    kd = ks[-1]                                            # the bridge on +Y
    P = M @ st.bridges["terminal_2000_a"][kd][2]
    rest = (M.to_3x3() @ Vector((0, -1, 0))).normalized()
    target = P + (Matrix.Rotation(math.radians(-35.0), 3, "Z") @ rest) * 17.0
    wr = 90.0
    R = Matrix.Rotation(math.radians(wr), 3, "Z")
    door_local = Vector((-2.84 - 0.25, -24.1, 0.0))
    wpos = Vector((target.x, target.y, 0.0)) - R @ door_local
    st.wide_at = (wpos.x, wpos.y, wr)
    dock(st, "terminal_2000_a", tp, kd, (target.x, target.y, 3.4))
    undocked(st, "terminal_2000_a", tp, ks[0])
    st.put("tower_2000_a", 140.0, -80.0, 0.0)
    st.put("hangar_2000_a", 92.0, -100.0, 0.0)
    st.put("aircraft_1994_widebody_a", *st.wide_at)
    st.put("aircraft_2042_clean_a", 96.0, -52.0, 90.0)
    wx, wy, _ = st.wide_at
    service(st, wx, wy, 90.0, (-2.84, -8.8), 64.0, 3.4, fuel_at=(14.0, 4.0), stairs=False)
    for k in range(4):                                # a train of baggage containers waiting by the widebody's hold
        st.put("prop_air_uld_a", wx - 12.0 - 2.2 * k, wy - 9.0, 90.0)
    for y in (-60.0, -20.0, 20.0, 60.0):
        st.put("prop_air_floodlight_a", 58.0, y, -90.0)
    for k in range(12):
        st.put("prop_air_fence_a", 130.0, 34.0 + 4.0 * k, 90.0)
        st.put("prop_air_fence_a", 130.0, -34.0 - 4.0 * k, 90.0)
    service(st, 96.0, -52.0, 90.0, (-2.05, -12.15), 40.0, 1.75, fuel_at=(9.0, 1.0))
    st.put("aircraft_1966_jet_a", 52.0, -26.0, 180.0)
    st.put("aircraft_2042_clean_a", 0.0, -150.0, 180.0)
    st.put("aircraft_1994_widebody_a_flight", 10.0, 200.0, 180.0, z=55.0, pitch=7.0, bank=0.0)
    return {"far": (80.0, -10.0, 0.0), "mid": (96.0, 6.0, 0.0), "near": (108.0, 10.0, 4.0), "air": (10.0, 200.0, 45.0), "dist": {"far": 800.0, "mid": 320.0}}


def scene_1935(st, a):
    for aid in ("aircraft_1934_twin_a", "aircraft_1922_biplane_a"):
        aircraft(st, aid)
    for bid in ("terminal_1930_a", "hangar_1930_a", "airport_windsock_a"):
        building(st, bid)
    props(st)
    for pid in ("airport_rwy_paved_end", "airport_rwy_paved_threshold", "airport_rwy_paved_tdz", "airport_rwy_paved_aim", "airport_rwy_paved_mid",
                "airport_rwy_paved_gap", "airport_taxi_straight", "airport_taxi_corner", "airport_taxi_hold", "airport_apron", "airport_apron_stand_01", "airport_apron_stand_02", "airport_apron_stand_03", "airport_apron_stand_04"):
        piece(st, pid)
    runway(st, "paved", 0.0, -200.0, 50)
    for y in range(-6, 5):
        st.put("airport_taxi_straight", 36.0, y * TILE + 4.0)
    for yl in (-7, 5):
        y = yl * TILE + 4.0
        st.put("airport_taxi_hold", 20.0, y, -90.0)
        st.put("airport_taxi_straight", 28.0, y, 90.0)
        st.put("airport_taxi_corner", 36.0, y, 180.0 if yl < 0 else -90.0)
    for ix in range(5, 9):
        for iy in range(-4, 4):
            x, y = ix * TILE + 4.0, iy * TILE + 4.0
            if ix == 7 and iy in (-3, 1):
                st.put(f"airport_apron_stand_{(-3, 1).index(iy) + 1:02d}", x, y, 90.0)
            else:
                apron(st, x, y)
    st.put("terminal_1930_a", 72.0 + 7.4, -2.0, -90.0)
    st.put("hangar_1930_a", 56.0, -58.0, 0.0)
    st.put("airport_windsock_a", 20.0, 70.0, 30.0)
    st.put("aircraft_1934_twin_a", 60.0 - 4.0, -3 * TILE + 4.0, 90.0)
    st.put("aircraft_1934_twin_a", 60.0 - 4.0, 1 * TILE + 4.0, 90.0)
    for k in range(3):
        st.put("prop_air_cart_a", 52.0 - 3.0 * k, -10.0, 10.0)
    st.put("prop_air_tug_a", 55.0, -12.5, 10.0)
    st.put("aircraft_1922_biplane_a", 36.0, -30.0, 180.0)
    st.put("aircraft_1934_twin_a_flight", 0.0, 150.0, 182.0, z=24.0, pitch=0.0, bank=6.0)
    for y in (-30.0, 30.0):
        st.put("prop_air_lamp_a", 86.0, y, 90.0)
    return {"far": (40.0, -8.0, 0.0), "mid": (58.0, -6.0, 0.0), "near": (66.0, -18.0, 2.5), "air": (0.0, 150.0, 18.0), "dist": {"far": 520.0, "mid": 200.0}}


SCENES = {"1925": scene_1925, "1935": scene_1935, "1965": scene_1965, "2005": scene_2005}


def main():
    from ttd import wb
    import surf
    a = args()
    sc = a.get("scene", "1965")
    K.init()
    import ac_export
    s = ac_export.install_surfaces()
    s.SURFACES.update(AK.SURFACES)
    s.SURFACES.update(AB.SURFACES)
    st = Stage()
    targets = SCENES[sc](st, a)
    surf.dress(True, True)
    g = grass()
    S = __import__("standards")
    S.MATERIALS["m_air_livery"] = ((0.02, 0.05, 0.16), 0.36, 0.0)
    S.MATERIALS["m_air_livery_fabric"] = ((0.18, 0.05, 0.035), 0.58, 0.0)
    surf.dress(True, True)
    ac_export.glass_opaque()
    if not a.get("nowx"):          # the shared weathering layer as the game draws it (no masks here: the engine-computable part)
        from weather import preview
        for k, objs in st.lib.items():
            if k.startswith("aircraft_"):      # without their masks the preview blotches bare metal; they carry their own story
                continue
            cat = "airport"
            for i, o in enumerate(objs):
                if o.type != "MESH":
                    continue
                try:
                    preview.apply(o, age=0.55 if cat == "airport" else 0.45, damp=0.3, soot=0.4, seed=i + len(k), category=cat,
                                  world=k.startswith("airport_rwy") or k.startswith("airport_taxi") or k.startswith("airport_apron"))
                except Exception as e:  # noqa: BLE001
                    print("preview failed for", o.name, e)
        ac_export.glass_opaque()
    dist = targets.get("dist", {})
    shots = {"far": (dist.get("far", 600.0), 135.0, 4.0, 40.0), "mid": (dist.get("mid", 250.0), 135.0, 2.8, 38.0), "near": (60.0, 85.0, 2.8, 28.0),
             "air": (260.0, 135.0, 2.8, 32.0)}
    bpy.context.scene.cycles.texture_limit_render = "1024"     # keeps the run under 4 GB with every library texture loaded
    print(f"stage {sc}: {len(st.placed)} objects placed, {sum(shapes.tri_count(o) for o in st.placed)} triangles")
    for name in [n for n in a.get("shots", "far,mid,near,air").split(",") if n and n != "none"]:
        wb.gamecam(st.placed, wb.out(f"stage_{sc}_{name}.jpg"), shot=shots[name], target=targets[name], samples=int(a.get("samples", 64)), ground=False,
                   figure=False)


if __name__ == "__main__":
    main()
