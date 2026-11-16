"""see (the cutaway): builds only the cutaway's masters (M_AssetCut, M_GlassCut, M_EmitCut, M_FoliageCut) against the
season and weathering functions the asset masters already use. Additive: it rebuilds no parameter collection and no
other material, so it is safe in a checkout that shares its Generated content (docs: the MPC trap, a rebuilt collection
re-ids its parameters and breaks the materials built before it). A full build_materials.py builds them too.

Run: tools/buildpc/ue-editor-python.sh game/Tools/Editor/see_materials.py
"""
import os
import sys

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import EAL, MAT, load, log  # noqa: E402
import build_materials  # noqa: E402


def used_function(material, prefix):
    """The MF_<prefix>_<stamp> a built master calls (its package dependency), else the newest of that name."""
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    opts = unreal.AssetRegistryDependencyOptions(include_soft_package_references=False, include_hard_package_references=True,
                                                 include_searchable_names=False, include_soft_management_references=False,
                                                 include_hard_management_references=False)
    try:
        deps = [str(d) for d in (reg.get_dependencies(f"{MAT}/{material}", opts) or [])]
    except Exception as e:  # the signature differs between engine versions
        log(f"see: dependencies of {material} not read: {e}")
        deps = []
    hits = sorted(d for d in deps if f"/{prefix}_" in d)
    if not hits:
        hits = sorted(str(p).split(".")[0] for p in EAL.list_assets(MAT, recursive=False) if f"/{prefix}_" in str(p))
        log(f"see: {material} names no {prefix}: the newest is taken")
    if not hits:
        raise RuntimeError(f"no {prefix}_* in {MAT}: run build_materials.py first")
    log(f"see: {material} -> {hits[-1]}")
    return unreal.load_asset(hits[-1])


def main():
    mpc = load(f"{MAT}/MPC_Season")
    if mpc is None:
        raise RuntimeError("no MPC_Season: run build_materials.py first")
    surface = used_function("M_Asset", "MF_SeasonSurface")
    weathering = used_function("M_Asset", "MF_Weathering")
    foliage = used_function("M_Foliage", "MF_SeasonFoliage")
    build_materials.build_cut_masters(mpc, surface, foliage, weathering)
    log("SEE_MATERIALS_OK")


if __name__ == "__main__":
    main()
