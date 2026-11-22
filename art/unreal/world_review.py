"""World scenery art review in the TilesLab (world-art helper): the review town of art/blender/tiles/town.py (written to
C:\\ttd\\export\\tiles\\_world_layout.json), with the review road strip in MI_Road / MI_RoadTown, placed as static mesh actors on a grass ground, lit like the game's AWbSky with
the values of game/Content/Data/tune.txt, and captured from the game camera (cam.fov 18, cam.tilt 38) at 3440 x 1440.

Runs in the full editor (it must tick so shaders compile and the viewport renders), started with -ExecCmds="py <this file>"
(-ExecutePythonScript quits the editor as soon as the file has run):
  art/unreal/world_capture.sh      (uploads, takes the build PC's game slot, starts the editor with this script, fetches the stills)
Writes C:/ttd/lab/<lab>/captures/<shot>_hr.png (the viewport's high-res screenshot through the shot's camera).
"""
import json
import math
import os

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
EXPORT = os.path.join(os.environ.get("TTD_EXPORT", r"C:\ttd\export"), "tiles")
OUT = os.path.join(os.path.dirname(os.path.dirname(HERE)), "captures")
TUNE = os.path.join(HERE, "tune_game.txt")          # a copy of game/Content/Data/tune.txt, uploaded beside this script
GROUPS = [("tw_", "Town"), ("rd_", "Town"), ("sc_", "Scenery"), ("rv_", "Review"), ("st_", "Station"), ("depot_", "Station"), ("track_", "Track"),
          ("veh_", "Vehicles"), ("tree_", "Trees")]
# the liveries of art/unreal/tiles_assets.py LIVERIES (world scenery), chosen per house by a hash of its tile as the game is
# asked to; None is the slot's default
LIV = {"tw_render": [None, "white", "ochre", "pink", "sage", "grey"], "tw_brick": [None, None, "buff", "dark", "orange"],
       "tw_door": [None, "red", "blue", "black", "brown", "cream"], "tw_shutter": [None, "blue", "red", "grey", "brown"],
       "tw_awning": [None, "red", "blue", "brown", "ochre"], "tw_rooftile": [None, "brown", "orange", "dark"],
       "tw_slate": [None, None, "purple", "green", "dark"]}


def hsh(*a):
    h = 2166136261
    for v in a:
        h = ((h ^ (int(v) & 0xFFFFFFFF)) * 16777619) & 0xFFFFFFFF
    return h


ROAD_MI = {"rv_road": "/Game/Tiles/Materials/MI_Road", "rv_road_town": "/Game/Tiles/Materials/MI_RoadTown"}
RES = (3440, 1440)
FOV = 18.0
TILT = 38.0
T = 1600.0
# shots: name, target (tiles x, y in Blender's axes), tiles across, yaw of the view (degrees, Blender's game_camera sense)
SHOTS = [("world_ue_centre_12", (5.5, 8.5), 12, -30.0), ("world_ue_village_12", (10.5, 10.5), 12, -30.0), ("world_ue_hamlet_12", (4.5, 3.5), 12, -30.0),
         ("world_ue_town_30", (8.0, 7.0), 30, -30.0), ("world_ue_town_60", (8.0, 7.0), 60, -30.0), ("world_ue_church_5", (5.5, 7.5), 5, -30.0),
         ("world_ue_street_5", (2.0, 8.5), 5, -60.0), ("world_ue_crossing_4", (4.5, 3.5), 4, -30.0), ("world_ue_centre_back_12", (5.5, 8.5), 12, 150.0),
         ("world_ue_townhall_3", (6.5, 9.2), 3, -30.0), ("world_ue_cottages_3", (3.5, 12.0), 3, 60.0)]
Z0 = 500.0          # the review stands one level up: the land material paints shore sand near level 0


def log(msg):
    unreal.log("=== world " + str(msg))


def tune():
    vals = {}
    if os.path.exists(TUNE):
        for line in open(TUNE, encoding="utf-8"):
            line = line.split("#")[0].strip()
            if "=" in line:
                k, v = line.split("=", 1)
                vals[k.strip()] = [float(x) for x in v.split()]
    return vals


def F(t, k, d):
    return t.get(k, [d])[0]


def Cv(t, k, d):
    v = t.get(k)
    return unreal.LinearColor(*(v + [1.0] * (4 - len(v)))) if v else unreal.LinearColor(*d, 1.0)


def mesh_path(name):
    for p, g in GROUPS:
        if name.startswith(p):
            return f"/Game/Tiles/{g}/SM_{name}"
    return f"/Game/Tiles/Misc/SM_{name}"


def spawn(cls, loc=(0, 0, 0), rot=(0, 0, 0)):
    return unreal.EditorLevelLibrary.spawn_actor_from_class(cls, unreal.Vector(*loc), unreal.Rotator(*rot))


def build_level():
    t = tune()
    # into the startup level as it is (a new level closed the offscreen editor at once)
    # light: AWbSky's setup (game/Source/Waybill/Private/WbSky.cpp) with the tune values
    sun = spawn(unreal.DirectionalLight)
    sc = sun.get_component_by_class(unreal.DirectionalLightComponent)
    sc.set_mobility(unreal.ComponentMobility.MOVABLE)
    sun.set_actor_rotation(unreal.Rotator(0.0, -F(t, "sun.elevation", 42.0), F(t, "sun.yaw", 35.0)), False)
    sc.set_intensity(F(t, "sun.lux", 9.0))
    sc.set_light_color(Cv(t, "sun.color", (1.0, 0.95, 0.88)))
    sc.set_editor_property("atmosphere_sun_light", True)
    sc.set_editor_property("light_source_angle", F(t, "sun.angle", 1.2))
    sc.set_editor_property("shadow_amount", F(t, "sun.shadow_amount", 0.85))
    sc.set_editor_property("dynamic_shadow_distance_movable_light", 140000.0)
    sky = spawn(unreal.SkyLight)
    skc = sky.get_component_by_class(unreal.SkyLightComponent)
    skc.set_mobility(unreal.ComponentMobility.MOVABLE)
    skc.set_editor_property("real_time_capture", True)
    skc.set_intensity(F(t, "sky.intensity", 1.0))
    skc.set_editor_property("lower_hemisphere_color", Cv(t, "sky.lower_color", (0.12, 0.13, 0.10)))
    atm = spawn(unreal.SkyAtmosphere)
    ac = atm.get_component_by_class(unreal.SkyAtmosphereComponent)
    ac.set_editor_property("aerial_pespective_view_distance_scale", F(t, "sky.aerial_scale", 0.15))
    ac.set_editor_property("height_fog_contribution", F(t, "sky.fog_contribution", 0.3))
    fog = spawn(unreal.ExponentialHeightFog)
    fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    fc.set_fog_density(F(t, "fog.density", 0.0035))
    fc.set_start_distance(F(t, "fog.start", 60000.0))
    if F(t, "cloud.enabled", 1.0) > 0.5:
        cl = spawn(unreal.VolumetricCloud)
        cc = cl.get_component_by_class(unreal.VolumetricCloudComponent)
        cc.set_layer_bottom_altitude(F(t, "cloud.bottom_km", 7.0))
        cc.set_layer_height(F(t, "cloud.height_km", 3.0))
        m = unreal.load_asset("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst")
        if m:
            cc.set_material(m)
    # cloud shadows as the sun's light function, as in the game
    cs = unreal.load_asset("/Game/Tiles/Materials/M_TileCloudShadow")
    if cs:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset("MI_WorldCloudShadow", "/Game/Review", unreal.MaterialInstanceConstant,
                                                                     unreal.MaterialInstanceConstantFactoryNew()) \
            if not unreal.EditorAssetLibrary.does_asset_exist("/Game/Review/MI_WorldCloudShadow") else unreal.load_asset("/Game/Review/MI_WorldCloudShadow")
        mi.set_editor_property("parent", cs)
        MEL = unreal.MaterialEditingLibrary
        MEL.set_material_instance_scalar_parameter_value(mi, "Scale", F(t, "cloud.shadow_scale_m", 220.0))
        MEL.set_material_instance_scalar_parameter_value(mi, "Coverage", F(t, "cloud.shadow_coverage", 0.38))
        MEL.set_material_instance_scalar_parameter_value(mi, "Softness", F(t, "cloud.shadow_softness", 0.12))
        MEL.set_material_instance_scalar_parameter_value(mi, "Strength", F(t, "cloud.shadow", 0.45))
        sc.set_editor_property("light_function_material", mi)
        sc.set_editor_property("light_function_fade_distance", 1e9)
    pp = spawn(unreal.PostProcessVolume)
    pp.set_editor_property("unbound", True)
    s = pp.get_editor_property("settings")
    for k, v in (("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL), ("auto_exposure_bias", F(t, "exposure.bias", 0.0)),
                 ("auto_exposure_apply_physical_camera_exposure", False), ("bloom_intensity", F(t, "post.bloom", 0.15)),
                 ("vignette_intensity", F(t, "post.vignette", 0.15)), ("motion_blur_amount", 0.0), ("scene_fringe_intensity", 0.0),
                 ("ambient_occlusion_intensity", F(t, "post.ao", 0.55)), ("ambient_occlusion_radius", F(t, "post.ao_radius", 400.0)),
                 ("color_saturation", unreal.Vector4(1, 1, 1, F(t, "post.saturation", 1.0))),
                 ("color_contrast", unreal.Vector4(1, 1, 1, F(t, "post.contrast", 1.0)))):
        try:
            s.set_editor_property(k, v)
            s.set_editor_property("override_" + k, True)
        except Exception as e:
            log(f"post {k}: {e}")
    pp.set_editor_property("settings", s)
    # ground: the land material on a big plane at the formation (the review layout is on flat land at level 0)
    plane = unreal.load_asset("/Engine/BasicShapes/Plane")
    g = spawn(unreal.StaticMeshActor, (8.0 * T, -7.0 * T, Z0 - 2.0))
    g.static_mesh_component.set_static_mesh(plane)
    g.set_actor_scale3d(unreal.Vector(128 * T / 100.0, 128 * T / 100.0, 1.0))
    land = unreal.load_asset("/Game/Tiles/Materials/MI_Land")
    if land:
        g.static_mesh_component.set_material(0, land)
    # the layout
    lay = json.load(open(os.path.join(EXPORT, "_world_layout.json"), encoding="utf-8"))
    cache, missing = {}, set()
    folder = "Layout"
    for name, x, y, z, yaw in lay["parts"]:
        p = mesh_path(name)
        if p not in cache:
            cache[p] = unreal.load_asset(p)
        m = cache[p]
        if m is None:
            missing.add(name)
            continue
        a = spawn(unreal.StaticMeshActor, (x * 100.0, -y * 100.0, Z0 + z * 100.0), (0.0, 0.0, -math.degrees(yaw)))
        a.static_mesh_component.set_static_mesh(m)
        if name.startswith("tw_") and name != "tw_square":
            v = hsh(int(x // 16), int(y // 16), 77)
            if (v >> 20) % 2 and name not in ("tw_church", "tw_townhall"):
                a.set_actor_scale3d(unreal.Vector(1.0, -1.0, 1.0))       # mirrored across its own X axis
            for i, sl in enumerate(m.get_editor_property("static_materials")):
                slot = str(sl.get_editor_property("material_slot_name"))
                if slot in LIV:
                    lv = LIV[slot][(v >> (3 * (list(LIV).index(slot) + 1))) % len(LIV[slot])]
                    mi = unreal.load_asset(f"/Game/Tiles/Materials/MI_{slot}__{lv}") if lv else None
                    if mi:
                        a.static_mesh_component.set_material(i, mi)
        if name.startswith("rv_"):
            for i, sl in enumerate(m.get_editor_property("static_materials")):
                mi = ROAD_MI.get(str(sl.get_editor_property("material_slot_name")))
                if mi and unreal.load_asset(mi):
                    a.static_mesh_component.set_material(i, unreal.load_asset(mi))
        a.set_folder_path(folder)
    log(f"placed {len(lay['parts'])} parts; missing meshes: {sorted(missing)}")
    cams = []
    for name, (tx, ty), tiles, vyaw in SHOTS:
        tgt = unreal.Vector(tx * T, -ty * T, Z0 + 200.0)
        dist = (tiles * T * 0.5) / math.tan(math.radians(FOV / 2))
        # Blender's game_camera puts the camera at target + d * dist, d = (cos t sin y, -cos t cos y, sin t) in Blender axes
        tr, yr = math.radians(TILT), math.radians(vyaw)
        d = (math.cos(tr) * math.sin(yr), math.cos(tr) * math.cos(yr), math.sin(tr))      # Unreal axes (y flipped)
        loc = unreal.Vector(tgt.x + d[0] * dist, tgt.y + d[1] * dist, tgt.z + d[2] * dist)
        look = unreal.MathLibrary.find_look_at_rotation(loc, tgt)
        cam = spawn(unreal.CameraActor, (loc.x, loc.y, loc.z), (0.0, look.pitch, look.yaw))
        cc = cam.camera_component
        cc.set_editor_property("field_of_view", FOV)
        cc.set_editor_property("aspect_ratio", RES[0] / RES[1])
        cc.set_editor_property("constrain_aspect_ratio", True)
        cam.set_actor_label(name)
        cams.append((name, cam))
    return cams


STATE = {"t0": None, "cams": None, "i": 0, "phase": "wait", "next": 0.0, "busy": False}


def tick(dt):
    if STATE["busy"]:            # building the level ticks Slate again: not re-entered
        return
    STATE["busy"] = True
    try:
        step()
    except Exception as e:
        log(f"step failed: {e}")
        raise
    finally:
        STATE["busy"] = False


def step():
    import time
    now = time.time()
    if STATE["t0"] is None:
        STATE["t0"] = now
        STATE["cams"] = build_level()
        STATE["next"] = now + float(os.environ.get("R1B_WARM", "150"))
        log("level built; warming up (shaders, Lumen, streaming)")
        return
    if now < STATE["next"]:
        return
    cams = STATE["cams"]
    if STATE["i"] >= len(cams):
        log("all shots done; quitting")
        unreal.unregister_slate_post_tick_callback(HANDLE)
        unreal.SystemLibrary.quit_editor()
        return
    name, cam = cams[STATE["i"]]
    if STATE["phase"] == "wait":
        ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
        ues.set_level_viewport_camera_info(cam.get_actor_location(), cam.get_actor_rotation())
        os.makedirs(OUT, exist_ok=True)
        ok = unreal.AutomationLibrary.take_high_res_screenshot(RES[0], RES[1], os.path.join(OUT, name + "_hr.png").replace("\\", "/"), camera=cam)
        log(f"shot {name}: high-res task {ok}")
        STATE["phase"] = "shot"
        STATE["next"] = now + 12.0
        return
    STATE["phase"] = "wait"
    STATE["i"] += 1
    STATE["next"] = now + 3.0


HANDLE = unreal.register_slate_post_tick_callback(tick)
log("registered")
