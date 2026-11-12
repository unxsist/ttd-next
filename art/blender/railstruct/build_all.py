"""Rebuilds everything the railstruct area owns, from scratch: every export with its sidecar, every review render and
both family shots.

    tools/buildpc/bl.sh railstruct art/blender/railstruct/build_all.py [-- --noexport]

  station.py     station_building_a (the hero): report, critique sheet, far / near / macro / road-side renders
  platforms.py   platform_side_8m, platform_side_plain_8m, platform_ramp_8m, platform_ramp_8m_m, platform_canopy_8m,
                 platform_canopy_end, footbridge_a
  viaduct.py     viaduct_arch_8m, viaduct_abutment, viaduct_pier_base
  yard.py        tunnel_portal_a, signal_box_a, water_tower_a, goods_shed_a, coal_stage_a, retaining_wall_8m
  family.py      the two family shots (nothing exported)
rs.py is the kit they all stand on. The GPT image swatches are read from art/2d/railstruct/swatch_*/ and processed once
into art/work/railstruct/tex/ on the build PC. About seven minutes on the RX 9070 XT.
"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from railstruct import family, platforms, station, viaduct, yard  # noqa: E402

for module in (station, platforms, viaduct, yard, family):
    print("=" * 20, module.__name__)
    module.main()
