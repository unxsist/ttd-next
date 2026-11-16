#!/usr/bin/env python3
"""Writes game/Content/Data/ui/cards.json from the card shot lists (art/out/brand/cards/cards_*.txt): one entry per
build-bar item and era, {item, year_from, texture}, the item id exactly as the build bar names it (WbUiGame.cpp,
UWbUiSubsystem::ApplyReal), and the brand's textures. The interface shows, for an item, the entry with the newest
year_from not after the game's year.
  python3 tools/brand/cards_manifest.py [--only-imported <list of imported card names>]"""
import glob, json, os, sys

here = os.path.dirname(os.path.abspath(__file__))
repo = os.path.dirname(os.path.dirname(here))
UI = "/Game/Generated/UI"


def obj(path):
    return path + "." + path.rsplit("/", 1)[1]


have = None
if "--only-imported" in sys.argv:
    have = set(open(sys.argv[sys.argv.index("--only-imported") + 1]).read().split())
cards = {}
for f in sorted(glob.glob(os.path.join(repo, "art/out/brand/cards/cards_*.txt"))):
    for line in open(f):
        p = line.split()
        if len(p) < 6:
            continue
        item, year = p[0], int(p[1])
        name = "T_Card_%s_%d" % (item.replace(".", "_"), year)
        if have is not None and name not in have:
            continue
        cards[(item, year)] = obj(UI + "/Cards/" + name)
order = ["track", "station", "depot", "signals", "upgrade", "guideway", "road", "road.stop", "road.bay", "road.depot",
         "water.canal", "water.lock", "water.quay", "water.shipyard", "air.airport", "land", "remove"]
entries = [{"item": i, "year_from": y, "texture": t} for (i, y), t in sorted(cards.items(), key=lambda kv: (order.index(kv[0][0]) if kv[0][0] in order else 99, kv[0][1]))]
out = {
    "about": "Build-bar card pictures (brand; tools/brand/README.md). For an item, use the entry with the newest year_from not after the game's year. Textures are UI textures (sRGB, no mips), 320 x 200.",
    "emblem": obj(UI + "/T_Emblem_Freightbound"),
    "logo": obj(UI + "/T_Logo_Freightbound"),
    "cards": entries,
}
dst = os.path.join(repo, "game/Content/Data/ui/cards.json")
os.makedirs(os.path.dirname(dst), exist_ok=True)
with open(dst, "w") as fh:
    json.dump(out, fh, indent=1)
    fh.write("\n")
print("cards.json:", len(entries), "cards,", len({e["item"] for e in entries}), "items")
