"""roads-engine (quality pass): the roads' own materials, under /Game/Generated/Materials/Roads. Rerunnable, headless.

  M_WbRoadSign            a sign's face: the era's sign sheet (2d's GPT images, art/2d/pass5/road_signs/signs_<era>/)
                          on UV0 (the engine maps each panel to its sign's rectangle on the sheet), lit, a little
                          sheen like enamel or retroreflective sheeting, a film of road dirt.
  MI_RoadSigns_<era>      one instance per sheet (1905 1935 1965 1995 2035).
  M_WbRoadSteel           galvanised steel for gantries, sign backs and posts (no texture).

Run: tools/buildpc/ue-editor-python.sh --no-sync --no-build game/Tools/Editor/roads_materials.py
Nothing here touches a shared master.
"""
import os
import sys

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import Graph, MP, import_texture, log, make_instance  # noqa: E402

MAT = "/Game/Generated/Materials/Roads"
TEX = "/Game/Generated/Textures/Roads"
REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
ERAS = (1905, 1935, 1965, 1995, 2035)


def sign_master():
    g = Graph(MAT, "M_WbRoadSign")
    S = unreal.MaterialSamplerType
    first = None
    for e in ERAS:
        src = os.path.join(REPO, "art", "2d", "pass5", "road_signs", f"signs_{e}", f"signs_{e}.png")
        if os.path.exists(src):
            first = import_texture(src, TEX, f"T_RoadSigns_{e}")
            break
    tex = g.tex_param("Sheet", first, S.SAMPLERTYPE_COLOR)
    # A little darker than the photograph's flat light (signs out of doors carry a film of road dirt).
    col = g.node(unreal.MaterialExpressionMultiply)
    g.link(tex, "RGB", col, "A")
    g.link(g.scalar("Dirt", 0.9), "", col, "B")
    g.out(col, "", MP.MP_BASE_COLOR)
    g.out(g.scalar("Roughness", 0.45), "", MP.MP_ROUGHNESS)
    g.out(g.scalar("Specular", 0.45), "", MP.MP_SPECULAR)
    return g.finish()


def steel():
    g = Graph(MAT, "M_WbRoadSteel")
    g.out(g.vector("Colour", (0.42, 0.43, 0.42)), "", MP.MP_BASE_COLOR)
    g.out(g.scalar("Metallic", 0.85), "", MP.MP_METALLIC)
    g.out(g.scalar("Roughness", 0.55), "", MP.MP_ROUGHNESS)
    return g.finish()


def main():
    master = sign_master()
    for e in ERAS:
        src = os.path.join(REPO, "art", "2d", "pass5", "road_signs", f"signs_{e}", f"signs_{e}.png")
        if not os.path.exists(src):
            log(f"roads: no sign sheet for {e} ({src})")
            continue
        tex = import_texture(src, TEX, f"T_RoadSigns_{e}")
        make_instance(master, MAT, f"MI_RoadSigns_{e}", textures={"Sheet": tex})
        log(f"roads: MI_RoadSigns_{e}")
    steel()


main()
