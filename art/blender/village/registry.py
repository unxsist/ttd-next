"""Every asset the village area exports: id -> how to build it, its category and footprint, and what the importer must know."""
import house


def _house(asset_id):
    def build():
        g, info = house.build(asset_id)
        return {"main": g}
    return build


ASSETS = {}

_HOUSE_NOTES = {
    "house_cottage_a": "Red-brick cottage, ridge along the street, two wall dormers. Front garden with picket fence inside the footprint.",
    "house_cottage_b": "Cream-plaster cottage with sage shutters and a half-hipped roof. Hedge boundary.",
    "house_cottage_c": "Limestone cottage, gable to the street, slate roof. Low stone garden wall.",
    "house_terrace_a": "Pair of terraced dwellings. X extent is the full 8 m tile on purpose: party walls at x = +/-4 are blank so tiles chain into rows (exported strict=False for the footprint margin).",
    "house_terrace_b": "Pair of terraced dwellings, brown brick, dormers. X extent is the full 8 m tile on purpose: blank party walls at x = +/-4 chain into rows (strict=False).",
    "house_villa_a": "Villa on 2 x 1 tiles: hipped slate roof, two-storey canted bay, open porch, walled garden.",
    "house_timber_a": "Timber-framed house with a jettied upper floor, gable to the street, outside brick chimney stack.",
    "house_corner_a": "L-shaped corner house: main range along the street, a wing with its gable to the street at the right.",
}
for _id, _p in house.HOUSES.items():
    fp = list(_p["footprint"])
    plot = _p.get("plot", (7.0, 7.0))
    ASSETS[_id] = dict(build=_house(_id), category="building", footprint=fp, footprint_m=[plot[0], plot[1]], strict=not _p.get("party", False),
                       notes=_HOUSE_NOTES[_id] + " Street side -Y. Anchors: chimney_a.. at the pot mouths (smoke), door at the front threshold. Vertex colour RGB is the tint "
                       "(tile, paint and plaster colours): it must multiply base colour.")


import church  # noqa: E402

ASSETS["church_a"] = dict(
    build=church.build_church, category="building", footprint=[2, 3], footprint_m=[15.0, 23.0],
    cam={"far": dict(shot=(270.0, 135.0, 1.4, 40.0), target=(0, 0, 9.0)), "near": dict(shot=(85.0, 85.0, 2.0, 30.0), target=(0, -5.0, 8.0)),
         "macro": dict(shot=(32.0, 85.0, 2.8, 24.0), target=(-1.5, -8.5, 3.0))},
    notes="Parish church: west tower with a slated octagonal spire toward the street (-Y), nave, chancel, porch on the -X side, walled churchyard with gravestones and yews. "
          "Spire tip about 29 m, top of the weathercock about 31.5 m. The weathercock is the rotor part church_a_weathercock: place it at 'at' and turn it about Z with the wind. "
          "Anchors: door (west door threshold), bell (belfry centre, for the bell sound). Vertex colour RGB is the tint and must multiply base colour.")
