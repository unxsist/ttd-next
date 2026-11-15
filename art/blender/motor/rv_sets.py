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

_coaches = C.SETS.get("coaches")
if _coaches is not None:              # the late re-run: the coaches (front edge) and the 1955 car (two-tone on the roof only)
    C.SETS["coaches_only"] = _coaches
    C.SETS["coaches"] = _combo("coaches_only", "c55")
C.SETS["c52"] = lambda: [v for v in C.SETS["coaches_only"]() if v.id == "coach_1952_a"] if "coaches_only" in C.SETS else []
