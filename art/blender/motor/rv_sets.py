"""Combined sets for few, long the build PC runs (each run waits at the build PC's memory gate): register them after every builder module.

    batch_roster   what the roster names: horse-drawn trio, 1905 steam bodies, tractors, 1962/1985 rigids, vans, coaches
    batch_scenery  the town's cars: modern rebuilds, 1960s-70s, 1930s, the missing decades
"""
import roadveh_cars as C


def _combo(*names):
    def build():
        out = []
        for n in names:
            if n in C.SETS:
                out += C.SETS[n]()
            else:
                print("rv_sets: no set", n)
        return out
    return build


C.SETS["batch_roster"] = _combo("horse", "lorries_1905", "tractors", "rigid2", "vans", "van35", "coaches")
C.SETS["batch_scenery"] = _combo("t2045", "modern", "sixties", "cars30", "decades")
