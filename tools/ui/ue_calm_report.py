#!/usr/bin/env python3
"""What the interface costs per frame, from a bracketed run (tools/ui/ue_scripts/calmperf.txt).

Each "calm_k" (or "demo_k") window is set against the mean of the two "none" windows around it, and kept
only when those two agree within 5 %: on a shared machine the unchanged scene swings from second to second,
and a pair measured across such a swing says nothing. The figure compared is the median frame of each window
(a hitch or a neighbour's burst moves the mean, not the middle frame).

  python3 tools/ui/ue_calm_report.py art/out/ui/ue/calmperf/perf.json
"""
import json, statistics, sys

rows = {r["name"]: r for r in json.load(open(sys.argv[1]))}
def pairs(what, none):
    out = []
    k = 0
    while f"{what}_{k}" in rows:
        a, b, c = rows.get(f"{none}{k}"), rows[f"{what}_{k}"], rows.get(f"{none}{k + 1}")
        k += 1
        if not a or not c: continue
        F, U, G = ("frame_med_ms", "gpu_med_ms", "game_med_ms") if "frame_med_ms" in b else ("frame_ms", "gpu_ms", "game_ms")
        base = (a[F] + c[F]) / 2
        quiet = abs(a[F] - c[F]) <= 0.05 * base
        out.append(dict(k=k - 1, base=base, with_ui=b[F], cost=b[F] - base, quiet=quiet,
                        gpu=b[U] - (a[U] + c[U]) / 2, game=b[G] - (a[G] + c[G]) / 2,
                        render=b["render_ms"] - (a["render_ms"] + c["render_ms"]) / 2,
                        p99=b["frame_p99_ms"], base_p99=(a["frame_p99_ms"] + c["frame_p99_ms"]) / 2))
    return out
for what, none, title in (("calm", "none_a", "calm default (top bar, build bar, mini-map, world labels)"), ("demo", "none_b", "showcase layout (-wbdemo: lines, vehicle window + live view, pinned live view, toast)")):
    ps = pairs(what, none)
    if not ps: continue
    print(title)
    for p in ps:
        print("  pair %d: no interface %.2f ms, with %.2f ms, cost %+.2f ms (gpu %+.2f, game thread %+.2f, render thread %+.2f) %s" % (p["k"], p["base"], p["with_ui"], p["cost"], p["gpu"], p["game"], p["render"], "" if p["quiet"] else "  [neighbours disagree: not counted]"))
    q = [p for p in ps if p["quiet"]]
    if q:
        c = [p["cost"] for p in q]
        print("  of which, medians over the quiet pairs: gpu %+.2f ms, game thread %+.2f ms, render thread %+.2f ms (the three run side by side: they do not add up)" % (
            statistics.median(p["gpu"] for p in q), statistics.median(p["game"] for p in q), statistics.median(p["render"] for p in q)))
        print("  quiet pairs %d of %d: cost median %+.2f ms, mean %+.2f ms, range %+.2f to %+.2f; no interface %.2f ms (%.0f fps), with it %.2f ms (%.0f fps); worst 1%% of frames %.1f ms against %.1f ms" % (
            len(q), len(ps), statistics.median(c), statistics.mean(c), min(c), max(c),
            statistics.mean(p["base"] for p in q), 1000 / statistics.mean(p["base"] for p in q),
            statistics.mean(p["with_ui"] for p in q), 1000 / statistics.mean(p["with_ui"] for p in q),
            statistics.mean(p["p99"] for p in q), statistics.mean(p["base_p99"] for p in q)))
    else:
        print("  no quiet pair: the machine was busy throughout; these numbers say nothing")
