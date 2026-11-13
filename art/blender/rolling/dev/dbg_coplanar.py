"""Debug: which pairs of pieces does the report call coincident? Usage: -- <module> <builder expr>"""
import os, sys, inspect, collections
HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, "..", ".."), os.path.join(HERE, "..")):
    sys.path.insert(0, p)
import numpy as np
from lib import report, shapes
import rs
which = (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else ["coach_a"])[0]
rs.init()
if which.startswith("coach"):
    import coaches as c
    objs, _ = c.body(which)
elif which.startswith("wagon"):
    import wagons as w
    objs, _ = w.BODIES[which]()
    objs += w.underframe()
elif which == "tender_a":
    import tender_a as t
    objs, _ = t.build_body()
else:
    import importlib
    m = importlib.import_module(which)
    objs, _ = m.build_body()
src = inspect.getsource(report.check)
src = src.replace("if len(coplanar_where) < 4:", "if True:").replace('coplanar_where.append(f"{a.part}/{b.part}")', 'coplanar_where.append((f"{a.part}/{b.part}", float(ar[k])))')
src = src.replace('f"{coplanar_area * 1e4:.1f} cm2 of coincident faces {sorted(set(coplanar_where))}"', '__import__("json").dumps(coplanar_where)')
ns = dict(report.__dict__)
exec(src, ns)
parts = {}
for i, o in enumerate(objs):
    parts.setdefault(o.name.split(".")[0], []).append(o)
plan = {"asset": "dbg", "parts": [{"name": k, "islands": [1, 99999], "allow_primitive": True, "flat_ok": True} for k in parts]}
rep = ns["check"](parts, plan, verbose=False)
import json
for ch in rep["checks"]:
    if ch["check"] == "coplanar_faces" and not ch["pass"]:
        tot = collections.Counter()
        for name, a in json.loads(ch["detail"]):
            tot[name] += a
        for name, a in tot.most_common(25):
            print(f"COPLANAR {a * 1e4:9.1f} cm2  {name}")
    if ch["check"] == "floating": print(ch["detail"])
