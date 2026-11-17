"""trains (night 5): rolling stock bent along the track, and cut off at a depot's door.

A car 25 m long on a kink's fillet (radius 7 to 30 m) cannot lie on the track as a rigid body: its ends swung metres off
the rails and the train read as a derailment ("a Spanish train crash"). These masters bend every vehicle body along the
track under it in the vertex shader, so it lies on the rails from end to end and its couplings meet the next vehicle's:

  M_AssetCar, M_AssetCarNoSnow, M_GlassCar, M_EmitCar   the bodies' masters (the game swaps each slot of a body batch
                                                        to the one matching its own master, WbTrainRender.cpp)
  M_AssetFade, M_GlassFade, M_EmitFade                  the depot doors' layer: the same bend, plus the door's cut (a
                                                        slot keeps its kind there: glass stays glass, a lamp a lamp)

Per-instance custom data (a body batch has CAR_FLOATS):
  0..11  as every asset master (random, shade, the weathering)
  12, 13 the lamps (M_Emit: head and tail end lit)
  14     half the vehicle's length, metres (0 or unset: no bend)
  15..22 the track's heading against the body's own at its mid, radians (+ turning left), at 4/4, 3/4, 2/4, 1/4 of
         half its length behind its mid, then 1/4 .. 4/4 ahead (0 at the mid itself): straight lines between them
  23..25 M_AssetFade: the door's cut, a vertical plane in world centimetres: kept where dot(P.xy, N) <= D
         (23, 24 = N, 25 = D; unset: nothing is cut)
The game's C++ (FWbTrainRender) and the core's bent_frame (core/src/present_pose.cpp) use the same sum, so parts posed
on the bent body (pantographs, loads, bogie pivots) sit where the body is drawn.

Run alone (additive: no parameter collection or other material is rebuilt, safe in a checkout that shares its
Generated content; see see_materials.py for the trap): tools/buildpc/ue-editor-python.sh game/Tools/Editor/car_materials.py
build_materials.py builds them too.
"""
import os
import sys

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import F1, F3, MAT, log  # noqa: E402

BEND_FIRST = 14
CLIP_FIRST = 23
CAR_FLOATS = 23

# Local space of an imported vehicle (Unreal, cm): X is the asset's left, +Y its front (the asset's -Y), Z up; origin at
# mid length on the centre line at rail top. Returns the offset in local cm; Theta is the heading turned at this vertex.
CAR_BEND = r"""
Theta = 0.0;
if (Half <= 0.0) return float3(0.0, 0.0, 0.0);
float th[9] = {Tm4, Tm3, Tm2, Tm1, 0.0, Tp1, Tp2, Tp3, Tp4};
float ax = LP.x * 0.01;
float s = LP.y * 0.01;
float q = Half * 0.25;
float h = s * 0.125;
float px = 0.0, py = 0.0;
for (int k = 0; k < 8; k++)
{
    float f = ((k + 0.5) * h) / q + 4.0;
    int i = clamp((int)floor(f), 0, 7);
    float a = lerp(th[i], th[i + 1], f - i);
    px += cos(a) * h;
    py += sin(a) * h;
}
float f = s / q + 4.0;
int i = clamp((int)floor(f), 0, 7);
float a = lerp(th[i], th[i + 1], f - i);
float sa, ca;
sincos(a, sa, ca);
Theta = a;
// asset space: ahead is -Y, left +X; the centre line's point px ahead and py left, and the vertex ax to its left
float3 P = float3(py + ax * ca, -px + ax * sa, 0.0);
return float3(P.x * 100.0 - LP.x, -P.y * 100.0 - LP.y, 0.0);
"""

# Turns a world-space normal with the bend (rail_materials.BEND_NORMAL, the same rotation in the instance's X-Y plane).
BEND_NORMAL = r"""
float st, ct;
sincos(Theta, st, ct);
float3 X2 = ct * Xw - st * Yw;
float3 Y2 = st * Xw + ct * Yw;
return normalize(N + dot(N, Xw) * (X2 - Xw) + dot(N, Yw) * (Y2 - Yw));
"""


def car_bend_nodes(g):
    """(world position offset, theta interpolated, Xw interpolated, Yw interpolated) of the car bend."""
    import rail_materials
    try:
        g.mat.set_editor_property("max_world_position_offset_displacement", 2500.0)
    except Exception as e:  # the property name differs between engine versions
        log(f"max_world_position_offset_displacement not set: {e}")
    pid = unreal.MaterialExpressionPerInstanceCustomData
    half = g.node(pid, data_index=BEND_FIRST, const_default_value=0.0)
    names = ["Tm4", "Tm3", "Tm2", "Tm1", "Tp1", "Tp2", "Tp3", "Tp4"]
    samples = [(n, g.node(pid, data_index=BEND_FIRST + 1 + k, const_default_value=0.0)) for k, n in enumerate(names)]
    lp = g.node(unreal.MaterialExpressionPreSkinnedPosition)
    off = g.custom(CAR_BEND, [("LP", lp), ("Half", half)] + samples, F3, "CarBend", outputs=[("Theta", F1)])
    src = rail_materials.enum_value(unreal.MaterialVectorCoordTransformSource, "TRANSFORMSOURCE_INSTANCE", "TRANSFORMSOURCE_PARTICLE_WORLD",
                                    "TRANSFORMSOURCE_LOCAL")
    to_world = g.node(unreal.MaterialExpressionTransform, transform_source_type=src, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    g.link(off, "", to_world, "")
    vi = unreal.MaterialExpressionVertexInterpolator
    theta = g.node(vi)
    g.link(off, "Theta", theta, "")
    xw = g.node(vi)
    g.link(rail_materials.instance_vector(g, 1, 0, 0), "", xw, "")
    yw = g.node(vi)
    g.link(rail_materials.instance_vector(g, 0, 1, 0), "", yw, "")
    return to_world, theta, xw, yw


def bend_normal(g, normal, theta, xw, yw):
    return g.custom(BEND_NORMAL, [("N", normal), ("Theta", theta), ("Xw", xw), ("Yw", yw)], F3, "CarBendNormal")


def door_cut(g):
    """1 where the door's plane keeps the surface, 0 beyond it (inside the depot's shed)."""
    pid = unreal.MaterialExpressionPerInstanceCustomData
    nx = g.node(pid, data_index=CLIP_FIRST, const_default_value=0.0)
    ny = g.node(pid, data_index=CLIP_FIRST + 1, const_default_value=0.0)
    d = g.node(pid, data_index=CLIP_FIRST + 2, const_default_value=1.0e9)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    return g.custom("return WP.x * Nx + WP.y * Ny <= D ? 1.0 : 0.0;", [("WP", wp), ("Nx", nx), ("Ny", ny), ("D", d)], F1, "DoorCut")


def door_mask(g):
    """The depot doors' layer: the door's plane cuts the vehicle off inside the shed. No dither (custom float 12 is the
    head lamps' there, as on the body: a vehicle keeps its lamps while it drives in)."""
    return door_cut(g)


def build_car_masters(surface, weathering):
    import build_materials as bm
    bm.build_asset(surface, weathering, "M_AssetCar", True, car=True)
    bm.build_asset(surface, weathering, "M_AssetCarNoSnow", False, car=True)
    bm.build_asset(surface, weathering, "M_AssetFade", False, fade=True, car=True)
    bm.build_glass(weathering, car=True)
    bm.build_emit(car=True)
    bm.build_glass(weathering, car=True, fade=True)
    bm.build_emit(car=True, fade=True)


def main():
    import see_materials
    surface = see_materials.used_function("M_Asset", "MF_SeasonSurface")
    weathering = see_materials.used_function("M_Asset", "MF_Weathering")
    build_car_masters(surface, weathering)
    log("CAR_MATERIALS_OK")


if __name__ == "__main__":
    main()
