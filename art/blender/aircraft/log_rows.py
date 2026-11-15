"""small machine: prints the asset-log table rows from the exported sidecars (python3 art/blender/aircraft/log_rows.py)."""
import json
import os

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))


def rows(cat, ids=None):
    d = os.path.join(ROOT, "art", "export", cat)
    out = []
    for f in sorted(os.listdir(d)):
        if not f.endswith(".json"):
            continue
        s = json.load(open(os.path.join(d, f)))
        if ids and not any(s["id"].startswith(i) for i in ids):
            continue
        what = (s.get("notes") or "").split(". COLOR_0")[0].split("; origin at")[0]
        tex = sorted({v["texture"] for v in (s.get("surfaces") or {}).values()})
        drawn = s.get("tris_all_parts_drawn")
        out.append(f"| `{s['id']}` | {what} | scripted Blender (`art/blender/aircraft/`); surfaces: {', '.join(tex) or 'flat'} | {s['tris']}"
                   + (f" / {drawn}" if drawn else "") + " |")
    return out


if __name__ == "__main__":
    print("\n".join(rows("aircraft")))
    print()
    print("\n".join(rows("airport")))
    print()
    print("\n".join(rows("prop", ["prop_air_"])))
