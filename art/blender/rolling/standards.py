"""The dimensions every rail vehicle of the Hollowbrook company shares, so they couple and line up.

Everything is in Blender metres. z = 0 is the TOP OF THE RAIL, the vehicle runs along Y with its nose at -Y, the origin is
at the middle of the length over couplers on the track centre line (docs/art/asset-contract.md).

Sides: the contract's example puts "left" at -X. With the nose at -Y that is the side on the left of the screen in the
default game camera (which looks north), and it is the crew's own right hand. Every sidecar here uses the contract's
meaning: left = -X, right = +X.

No engine types, no simulation code: pure numbers, imported by every builder in this folder.
"""

# ---------------------------------------------------------------- track
GAUGE = 1.435                 # between the inner rail faces
RAIL_HEAD = 0.07              # width of the rail head
RAIL_TOP_ABOVE_GROUND = 0.45  # the terrain is at z = -0.45 for rolling stock (wb.RAIL_TOP)
MIN_CURVE_RADIUS = 30.0       # the tight model-railway curves of the layout
MAX_RIGID_SPAN = 12.5         # no vehicle is longer than this between its outer axles or bogie pivots

# ---------------------------------------------------------------- loading gauge
MAX_WIDTH = 2.70              # over everything that does not move
MAX_HEIGHT = 4.00             # chimney top, above the rail

# ---------------------------------------------------------------- wheels (every wheel, whatever its diameter)
WHEEL_BACK_X = 0.680          # the back (inner) face of every tyre: back-to-back 1.360
TYRE_WIDTH = 0.135            # so the outer face of a tyre is at x = 0.815
FLANGE_DEPTH = 0.030          # below the tread, i.e. the flange tip is at radius + 0.030
FLANGE_THICK = 0.032
TREAD_X = 0.7525              # where the tread rides on the rail head centre (GAUGE / 2 + RAIL_HEAD / 2)
AXLE_RADIUS = 0.085

# Wheel diameters per class (on the tread). The radius is the height of the axle above the rail.
WHEEL_DIAMETER = {
    "driver_express": 1.90,   # the 4-4-0's coupled wheels
    "driver_goods": 1.30,     # the 0-6-0 tank
    "bogie_loco": 1.05,       # leading bogie of the express engine
    "tender": 1.20,
    "coach": 1.05,
    "wagon": 0.95,
}
WHEEL_SPOKES = {"driver_express": 20, "driver_goods": 14, "bogie_loco": 10, "tender": 12, "coach": 8, "wagon": 8}

# ---------------------------------------------------------------- buffers and couplings
BUFFER_Z = 1.05               # centre of the buffers above the rail
BUFFER_X = 0.86               # buffers are 1.72 m apart
BUFFER_HEAD_R = 0.20          # the round head (0.40 m across)
BUFFER_HEAD_THICK = 0.045
BUFFER_LENGTH = 0.48          # head face to the face of the buffer beam
BUFFER_CLEAR = 0.03           # each buffer face stops this far short of the coupling plane (6 cm of air between two heads)
COUPLER_Z = 1.05              # the draw hook is on the buffer centre line
HOOK_REACH = 0.24             # the hook's throat is this far behind the coupling plane; the link hangs between two hooks
BEAM_HEIGHT = 0.46            # buffer beam / headstock: centred a little above the buffers
BEAM_THICK = 0.11
BEAM_Z0 = 0.84                # bottom of the buffer beam
# A vehicle's "length over couplers" L is the distance between its two coupling planes at y = -L/2 and y = +L/2. Couple two
# vehicles by putting those planes together: the buffer heads then stand 6 cm apart and the hooks 0.48 m apart.
# On a 30 m curve the inner buffers of two 14 m coaches overlap by about 0.2 m: that is how tight model curves look, and the
# simulation may open the gap on curves if it wants to hide it.

# ---------------------------------------------------------------- underframe heights shared by the hauled stock
SOLEBAR_Z0 = 0.86             # bottom of the solebar (the long side girder) of coaches and wagons
SOLEBAR_H = 0.26
FLOOR_Z = 1.22                # top of the floor of coaches and wagons
FOOTPLATE_Z = 1.38            # running plate of the engines and the tender's front platform

# ---------------------------------------------------------------- the livery: slot name -> (linear RGB, roughness, metallic)
# Slot prefixes are the contract's: m_ takes snow, nosnow_ never does (wheels, running gear, undersides), glass_, emit_.
# The same slot names are used on every vehicle, so Unreal needs one material instance per name for the whole fleet.
# Colours are linear (scene-referred) RGB, picked against the key art: saturation a notch above reality, never neon.


def _srgb(r, g, b):
    def lin(c):
        c /= 255.0
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    return (round(lin(r), 4), round(lin(g), 4), round(lin(b), 4))


MATERIALS = {
    # paint: satin, deep colour, a soft highlight
    "m_paint_green":      (_srgb(17, 58, 36), 0.27, 0.0),     # deep bottle green (second pass: darker and less saturated, as real coach enamel)
    "m_paint_black":      (_srgb(24, 24, 26), 0.42, 0.0),     # smokebox, cab roof, running plate, tank engine
    "m_paint_black_matt": (_srgb(27, 26, 25), 0.74, 0.0),     # heat-proof black that has been hot: smokebox, chimney; tarred canvas and coal
                                                             # space plating. Matt where m_paint_black is satin (second pass)
    "m_paint_red":        (_srgb(178, 30, 24), 0.36, 0.0),    # buffer beams, the tank engine's lining
    "m_paint_claret":     (_srgb(92, 16, 36), 0.30, 0.0),     # coach lower panels, doors and beading: deep wine red
    "m_paint_cream":      (_srgb(236, 220, 176), 0.36, 0.0),  # coach upper panels
    "m_paint_grey":       (_srgb(122, 122, 116), 0.55, 0.0),  # goods wagon bodies: lead grey
    "m_lining":           (_srgb(204, 172, 92), 0.34, 0.0),   # straw lining (second pass: paler, less gold)
    "m_roof":             (_srgb(110, 110, 106), 0.75, 0.0),  # coach and van roofs: white lead gone grey under the smoke (quality pass: was 172, read as white from above)
    "m_wood":             (_srgb(108, 90, 72), 0.78, 0.0),    # bare old timber: footboards, wagon floors, boards whose paint has gone
    "m_wood_grey":        (_srgb(104, 104, 98), 0.72, 0.0),   # goods wagon boards and framing in lead grey paint. Named m_wood_* so the shared
                                                             # layer weathers it as wagon timber, not as engine enamel (second pass)
    "m_wood_bare":        (_srgb(168, 140, 100), 0.80, 0.0),  # a plank replaced this year and never painted (second pass)
    "m_iron":             (_srgb(40, 35, 32), 0.62, 0.0),     # wagon ironwork: strapping, corner plates, stanchions, door gear. The shared layer
                                                             # rusts it and lets it run (second pass)
    "m_coal":             (_srgb(20, 20, 22), 0.50, 0.0),
    "m_coal_bright":      (_srgb(30, 30, 34), 0.21, 0.0),     # the glassy bands of a coal seam: the faces that glint (second pass)
    "m_paint_scale":      (_srgb(214, 208, 196), 0.90, 0.0),  # what dries on the paint: limescale, ash, chalk, dried water. Its vertex colour
                                                             # takes it down to the colour it lies on; named m_paint_* so the shared layer
                                                             # weathers it with the paint around it (second pass)
    "m_wood_dark":        (_srgb(58, 42, 30), 0.72, 0.0),     # oiled and trodden timber: cab floor, tender front, tool boxes (second pass)
    # bright metal: polished
    "m_brass":            (_srgb(224, 172, 72), 0.22, 1.0),
    "m_copper":           (_srgb(206, 112, 72), 0.24, 1.0),
    "nosnow_steel":       (_srgb(196, 198, 202), 0.28, 1.0),  # rods, slide bars, buffer heads, tyre treads, handrails
    # running gear and undersides
    "nosnow_wheel_green": (_srgb(17, 58, 36), 0.34, 0.0),     # the express engine's and tender's wheel centres
    "nosnow_black":       (_srgb(22, 22, 24), 0.50, 0.0),     # frames, wheels, brake gear, underframes
    "nosnow_interior":    (_srgb(132, 98, 66), 0.70, 0.0),    # cab and compartment insides: warm varnished wood
    "nosnow_seat":        (_srgb(52, 62, 104), 0.88, 0.0),    # compartment seats: blue moquette (second pass: duller, worn)
    "nosnow_cloth":       (_srgb(44, 40, 38), 0.92, 0.0),     # dark cloth behind glass: passengers' coats and hats, luggage nets, tarpaulins' undersides (second pass)
    "nosnow_skin":        (_srgb(188, 150, 124), 0.65, 0.0),  # a passenger's face, seen through a window from far away (second pass)
    # ---- the 2050 maglev (maglev.py). Livery film on aluminium, in the county's colours: the 1905 engine's green and straw
    "m_paint_film_ivory": (_srgb(212, 207, 194), 0.36, 0.0),  # body: pale warm grey-white film, gone a little chalky
    "m_paint_film_green": (_srgb(17, 58, 36), 0.34, 0.0),     # lower body, doors: the county's bottle green
    "m_paint_film_white": (_srgb(226, 222, 212), 0.30, 0.0),  # the Swift (2045): warm white, satin
    "emit_strip":         (_srgb(214, 232, 255), 0.50, 0.0),  # the Swift's 2 cm light strip: white-blue, an accent
    "m_paint_film_grey":  (_srgb(112, 114, 112), 0.56, 0.0),  # roof and roof equipment
    "m_paint_film_black": (_srgb(13, 14, 15), 0.10, 0.0),     # the window band: black ceramic frit behind bonded glass
    "m_paint_film_dark":  (_srgb(50, 52, 54), 0.50, 0.0),     # levitation frame fairings, end walls: charcoal
    "nosnow_black_rubber": (_srgb(19, 19, 20), 0.82, 0.0),    # door seals, gaskets, gangway bellows, wiper arms
    "nosnow_lining_pale": (_srgb(190, 186, 178), 0.62, 0.0),  # interior wall and ceiling panels
    "nosnow_floor_dark":  (_srgb(56, 58, 60), 0.72, 0.0),     # interior floor
    "nosnow_lens_dark":   (_srgb(24, 24, 26), 0.10, 0.0),     # lamp housings and unlit lamp lenses
    "glass_saloon":       (_srgb(255, 222, 176), 0.06, 0.0),  # saloon and door windows. Its colour is the LIGHT INSIDE (warm white):
                                                             # the engine's glass shows a dark room by day and takes this colour
                                                             # when its Glow is raised at dusk. Review renders draw it dark (LIT_GLASS)
    "emit_cabin":         (_srgb(255, 226, 190), 0.50, 0.0),  # the saloon's ceiling light lines
    "emit_head":          (_srgb(255, 246, 232), 0.50, 0.0),  # LED head lamps
    "emit_display":       (_srgb(255, 150, 40), 0.50, 0.0),   # amber destination displays (no text)
    # ---- road vehicles (roadveh.py). The paint slots are near-white: the engine tints them per vehicle from an era palette
    "m_car_paint":        (_srgb(232, 232, 230), 0.32, 0.0),
    "m_bus_paint":        (_srgb(232, 232, 230), 0.36, 0.0),
    "m_lorry_paint":      (_srgb(232, 232, 230), 0.40, 0.0),
    "m_bus_relief":       (_srgb(218, 206, 170), 0.40, 0.0),  # the cream relief band of a bus livery (fixed)
    "m_chrome":           (_srgb(206, 208, 212), 0.16, 1.0),  # bumpers, grilles, hubcaps, trim: the shared layer dulls it
    "m_car_trim":         (_srgb(28, 29, 30), 0.62, 0.0),     # black plastic and rubber trim on the body
    # night 3 freight wagons: paints and the loads (m_load_*: the recipe leaves a fresh load unweathered)
    "m_paint_black_tank": (_srgb(26, 26, 27), 0.46, 0.0),    # oil tank barrels of the early railway (pitch black, oily)
    "m_paint_tank_grey":  (_srgb(96, 99, 100), 0.50, 0.0),   # 1970 bogie tank: mid grey
    "m_paint_bauxite":    (_srgb(112, 62, 44), 0.55, 0.0),   # 1970 corporate freight brown
    "m_paint_wagon_steel": (_srgb(78, 80, 80), 0.58, 0.0),   # early steel ore hopper and plate wagon ironwork: grey gone rusty
    "m_load_bark":        (_srgb(82, 70, 58), 0.88, 0.0),    # conifer bark on logs
    "m_load_logend":      (_srgb(196, 168, 124), 0.80, 0.0), # cut log ends (sapwood, heartwood, rings from the texture)
    "m_load_plank":       (_srgb(194, 170, 128), 0.78, 0.0), # sawn softwood, a few months in the yard
    "m_load_plank_end":   (_srgb(178, 150, 108), 0.82, 0.0),
    "m_load_sticker":     (_srgb(120, 100, 76), 0.85, 0.0),  # spacer sticks and dunnage
    "m_load_ore":         (_srgb(104, 52, 38), 0.90, 0.0),   # haematite: red-brown
    "m_load_ore_bright":  (_srgb(70, 58, 60), 0.55, 0.35),   # broken faces with a dull metallic sheen
    "m_load_plate":       (_srgb(70, 72, 76), 0.62, 0.55),   # hot-rolled plate: blue-grey mill scale, flash rust
    "m_load_coil":        (_srgb(66, 68, 72), 0.58, 0.6),    # hot-rolled coil
    "m_load_strap":       (_srgb(120, 122, 124), 0.45, 0.8), # steel banding and chains
    "m_wheel_paint":      (_srgb(96, 97, 95), 0.55, 0.0),    # painted steel wheels, bumpers and tanks: worn silver-grey paint (a dielectric: metallic mirrored the warm sun as beige)
    "m_canvas":           (_srgb(112, 108, 92), 0.88, 0.0),   # lorry tilts, tourer hoods: proofed canvas
    "nosnow_rubber":      (_srgb(22, 22, 23), 0.86, 0.0),     # tyres
    "glass_car":          (_srgb(22, 27, 31), 0.05, 0.0),     # car glass: a dark cabin behind it (no interior is modelled)
    "emit_indicator":     (_srgb(255, 150, 30), 0.50, 0.0),   # amber indicators (dark unless lit: the engine switches them)
    # special
    "glass_window":       (_srgb(30, 40, 46), 0.06, 0.0),
    "emit_firebox":       (_srgb(255, 150, 50), 0.50, 0.0),
    "emit_lamp":          (_srgb(255, 236, 190), 0.50, 0.0),
    "emit_tail":          (_srgb(255, 40, 24), 0.50, 0.0),    # the red tail lamp of the last vehicle
}

# Lining of the green engines: a black band between two thin straw lines, set in from the edge of each panel.
LINING_INSET = 0.060
LINING_LINE = 0.011
LINING_BAND = 0.028
LINING_CORNER = 0.085

# ---------------------------------------------------------------- style: "slightly idealized" (style bible)
THIN_SCALE = 1.2              # handrails, rods, pipes are 20 % thicker than real
HANDRAIL_R = 0.019            # radius of a handrail (real: 0.016)
PIPE_R = 0.022
BEVEL = 0.006                 # the default real bevel on plate edges

# Glass slots whose base colour is the light behind them (see glass_saloon): the colour review renders use by day.
LIT_GLASS = {"glass_saloon": _srgb(26, 34, 38)}
