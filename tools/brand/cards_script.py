#!/usr/bin/env python3
"""A shot list from cards_scene (item year_from x y dist bearing) as an interface script: the interface off, the
camera on each item at the game's pitch, a PNG still each (card_<item>_<year_from>.png).
  python3 tools/brand/cards_script.py <cards_YYYY.txt> [pitch] > script.txt"""
import sys
pitch = float(sys.argv[2]) if len(sys.argv) > 2 else 42.0
print("capture off\nmode real\nui off\nwait 900")
first = True
for line in open(sys.argv[1]):
    p = line.split()
    if len(p) < 6:
        continue
    item, yf, x, y, dist, bearing = p[0], p[1], float(p[2]), float(p[3]), float(p[4]), float(p[5])
    pt = float(p[6]) if len(p) > 6 else pitch
    print(f"cam set {x:.0f} {y:.0f} {bearing:.0f} {pt:.0f} {dist:.0f}")
    print("wait 600" if first else "wait 360")   # streaming and the ground's detail settle
    first = False
    print(f"shot card_{item}_{yf}")
    print("wait 10")
print("quit")
