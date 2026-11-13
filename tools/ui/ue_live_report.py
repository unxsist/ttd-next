#!/usr/bin/env python3
"""Prints the live-view cost table from a run of tools/ui/ue_scripts/live.txt.

    python3 tools/ui/ue_live_report.py art/out/ui/ue/live/perf.json [quiet factor, default 1.2]

Every configuration was measured as "a b a b ... a" (a = off or frozen, b = on). Each b is compared with the
mean of the two a windows around it. the build PC is shared: a b is only kept when both of its neighbours ran within
the quiet factor of the fastest a window of the whole run, and agree with each other within 10 %. The table
gives the median cost of the kept samples, how many were kept, and their range.
"""
import json
import statistics
import sys

rows = json.load(open(sys.argv[1]))
factor = float(sys.argv[2]) if len(sys.argv) > 2 else 1.2
groups = {}
for r in rows:
    name, phase = r["name"].rsplit(".", 1)
    groups.setdefault(name, {})[phase] = r
quiet = min(r["frame_ms"] for r in rows if r["name"].rsplit(".", 1)[1].startswith("a"))
print("quiet baseline (fastest off window): %.2f ms = %.0f fps; a sample counts when its neighbours are under %.2f ms" % (quiet, 1000 / quiet, quiet * factor))
print("%-26s %5s %9s %9s %10s %10s %15s" % ("configuration", "kept", "off ms", "on ms", "frame cost", "gpu cost", "cost range"))
for name, g in groups.items():
    costs, gcosts, offs, ons = [], [], [], []
    n = sum(1 for k in g if k.startswith("b"))
    for i in range(n):
        a0, b, a1 = g.get("a%d" % i), g.get("b%d" % i), g.get("a%d" % (i + 1))
        if not (a0 and b and a1):
            continue
        if max(a0["frame_ms"], a1["frame_ms"]) > quiet * factor or abs(a0["frame_ms"] - a1["frame_ms"]) > 0.1 * min(a0["frame_ms"], a1["frame_ms"]):
            continue
        off = 0.5 * (a0["frame_ms"] + a1["frame_ms"])
        costs.append(b["frame_ms"] - off); gcosts.append(b["gpu_ms"] - 0.5 * (a0["gpu_ms"] + a1["gpu_ms"])); offs.append(off); ons.append(b["frame_ms"])
    if not costs:
        print("%-26s %2d/%-2d   (no quiet sample)" % (name, 0, n))
        continue
    print("%-26s %2d/%-2d %9.2f %9.2f %10.2f %10.2f   %5.2f to %5.2f" % (name, len(costs), n, statistics.median(offs), statistics.median(ons), statistics.median(costs), statistics.median(gcosts), min(costs), max(costs)))
