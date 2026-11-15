"""Civic lettering: 2d's GPT-image sheets of building names (art/2d/pass5/civic/civic_lettering_<era>/, five 8:1 strips each
on #808080) cut and packed into one atlas per era by art-town's packer (town/town_signs.py), with our own sources.

    civic_signs.board(g, "civic_1890", i, cx, y, z0, h, w=None)   a flat sign facing -Y at depth y, item i of the era

Index order (reading order of the sheets, as 2d's cells.txt lists them):
  civic_1890: 0 TOWN HALL, 1 MARKET HALL 1878, 2 BOARD SCHOOL 1895, 3 PROVIDENCE CHAPEL 1884, 4 COUNTY BANK,
              5 PUBLIC LIBRARY, 6 FIRE STATION, 7 PUBLIC BATHS, 8 BRIDGEFORD ALES, 9 T. HARKER & SONS CORN WAREHOUSE
  civic_1905: 0 STATION HOTEL, 1 POST OFFICE, 2 POLICE, 3 COTTAGE HOSPITAL 1902, 4 MECHANICS INSTITUTE
  civic_1930: 0 FIRE STATION, 1 COUNTY SCHOOL, 2 LIDO, 3 GARRETT & LOWE, 4 THE MOTOR INN
  civic_1965: 0 SWIMMING POOL, 1 WESTFIELD SCHOOL, 2 THE PLOUGH, 3 FIRE STATION, 4 HEALTH CENTRE
  civic_1995: 0 LEISURE CENTRE, 1 RETAIL PARK (pylon), 2 TRADEWELL, 3 GREENSTACK FARMS, 4 NORTHFOLD DATA
The atlas is generated (art/work/civic/, not committed); a missing sheet leaves the board out (board returns 0).
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
TOWN = os.path.abspath(os.path.join(HERE, "..", "town"))
if TOWN not in sys.path:
    sys.path.append(TOWN)

import mats  # noqa: E402
import town_signs  # noqa: E402

SRC = os.path.join(ROOT, "art", "2d", "pass5", "civic")
WORK = os.path.join(ROOT, "art", "work", "civic")
STRIP = (1010, 126)
ATLASES = {
    "civic_1890": [("name", "civic_lettering_1890", 5, STRIP), ("name", "civic_lettering_1890b", 5, STRIP)],
    "civic_1905": [("name", "civic_lettering_1905", 5, STRIP)],
    "civic_1930": [("name", "civic_lettering_1930", 5, STRIP)],
    "civic_1965": [("name", "civic_lettering_1965", 5, STRIP)],
    "civic_1995": [("name", "civic_lettering_1995", 5, STRIP)],
}


class _Swap:
    """town_signs' packer reads its module globals SRC, WORK and ATLASES: point them at ours for the call."""

    def __enter__(self):
        self.old = (town_signs.SRC, town_signs.WORK, dict(town_signs.ATLASES))
        town_signs.SRC, town_signs.WORK = SRC, WORK
        town_signs.ATLASES.update(ATLASES)
        return self

    def __exit__(self, *a):
        town_signs.SRC, town_signs.WORK = self.old[0], self.old[1]
        town_signs.ATLASES.clear()
        town_signs.ATLASES.update(self.old[2])


def build(name):
    with _Swap():
        return town_signs.build(name)


def available(name):
    return any(os.path.exists(os.path.join(SRC, job, job + ".png")) for (_k, job, _n, _b) in ATLASES[name])


def board(g, name, i, cx, y, z0, h, w=None):
    """Item i of the era's names as a flat sign facing -Y at depth y, centred on cx, foot at z0, h tall (w wide, or as its
    aspect makes it). Returns the width, or 0 when the sheet is not there yet."""
    if not available(name):
        return 0.0
    slot = "m_" + name
    if slot not in mats.SLOTS:
        mats.SLOTS[slot] = dict(tex=name, tile=1.0, rough=0.6, flat=mats.srgb("#8A8072"), raw=True)
    with _Swap():
        build(name)
        town_signs._META.pop(name, None)
        return town_signs.board(g, name, "name", i, cx, y, z0, h, w=w, slot=slot)


# the slots exist from import on, so mats.prepare_textures (run once at the start of a build) loads their atlases
for _name in ATLASES:
    mats.SLOTS.setdefault("m_" + _name, dict(tex=_name, tile=1.0, rough=0.6, flat=mats.srgb("#8A8072"), raw=True))

_mats_source = mats._source


def _source(name):
    if name in ATLASES:
        try:
            return build(name)
        except Exception as e:  # noqa: BLE001
            print(f"civic_signs: atlas {name} failed: {type(e).__name__}: {e}")
            return None
    return _mats_source(name)


mats._source = _source
