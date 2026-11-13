"""Rebuilds everything the railstruct area owns, from scratch: every export with its sidecar, every review render and
both family shots.

    tools/buildpc/bl.sh railstruct art/blender/railstruct/build_all.py [-- --noexport]

  station.py     station_building_a (the hero): report, critique sheet, far / near / macro / road-side renders
  platforms.py   platform_side_8m, platform_side_plain_8m, platform_ramp_8m, platform_ramp_8m_m, platform_canopy_8m,
                 platform_canopy_end, footbridge_a
  bridges.py     the three bridge kits (docs/art/asset-contract.md, "Bridge kits"): bridge_arch_*, bridge_girder_*,
                 bridge_viaduct_*
  weir.py        weir_a, weir_end_a, weir_end_a_m
  yard.py        tunnel_portal_a, signal_box_a, water_tower_a, goods_shed_a, coal_stage_a, bridge_road_stone_a,
                 retaining_wall_8m
  family.py      the two family shots of the second pass (nothing exported)
Not rebuilt here: viaduct.py's viaduct_arch_8m, viaduct_abutment and viaduct_pier_base are retired (the bridge kits
replace them; their exports stay until the engine has switched). Run viaduct.py by itself if they are ever needed.
The in-site review (the bridges over water at the map's levels, the weir, the road bridge, the platform ends) is
sites.py; run it after this, it reads the exports.
rs.py is the kit they all stand on. The GPT image swatches are read from art/2d/railstruct/swatch_*/ and processed once
into art/work/railstruct/tex/ on the build PC. About seven minutes on the RX 9070 XT.
"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from railstruct import bridges, family, platforms, station, weir, yard  # noqa: E402

for module in (station, platforms, bridges, weir, yard, family):
    print("=" * 20, module.__name__)
    module.main()
