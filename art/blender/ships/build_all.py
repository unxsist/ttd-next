"""Rebuilds everything the ships area owns: the texture library, the eight vessels, the canal pieces, the locks (rise 1 to 4 m)
and their gates, the quays, the dock cranes and the boatyard. Review renders are separate (sstage.py).

    tools/buildpc/bl.sh ships art/blender/ships/build_all.py [-- --only=vessels|waterways|textures]
    tools/buildpc/bl.sh ships art/blender/ships/sstage.py -- --only=ship_packet_1850_a,lock_r2,quay_1850,quay_1975,boatyard,canals

Each builder also runs on its own (see its docstring). Keep a run under 30 minutes: the full set takes about 15 on a quiet the build PC.
"""
import importlib
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.append(HERE)
import sk  # noqa: E402

VESSELS = ["narrowboat", "barge", "launch", "packet", "steamer", "collier", "motorbarge", "coaster", "bulk", "ferry", "container", "cargo2040", "waterbus", "containerbarge", "hydrofoil", "pushconvoy", "eferry"]
WATERWAYS = ["canal", "lock", "quay", "cranes", "sts", "terminal", "boatyard"]


def main():
    only = str(sk.ARGS.get("only", "textures,vessels,waterways")).split(",")
    if "textures" in only:
        import runpy
        runpy.run_path(os.path.join(HERE, "surfaces_build.py"), run_name="__main__")
    mods = (VESSELS if "vessels" in only else []) + (WATERWAYS if "waterways" in only else [])
    for name in mods:
        m = importlib.import_module(name)
        print(f"BUILD {name}")
        m.build({k: v for k, v in sk.ARGS.items() if k not in ("only",)})


if __name__ == "__main__":
    main()
