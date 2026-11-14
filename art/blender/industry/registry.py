"""Every asset the industry area exports: id -> how to build it, its footprint, and what the importer must know.
The ids are fixed by the simulation (content/industries.wbdata, docs/core/api.md section 15.5)."""
import colliery

_N = (" Front (-Y) is the yard's railway side. Origin at the middle of the footprint on the levelled yard (z = 0). Vertex colour RGB is the tint "
      "and must multiply base colour. The yard's own ground (cinders, mud, setts) is part of the mesh and covers the whole footprint a few cm proud, "
      "its rim sunk 7 cm below z = 0; puddles are flat sheets on slot glass_water_puddle set into hollows of it.")

ASSETS = {
    "industry_colliery": dict(
        build=colliery.build, category="building", footprint=[3, 3], footprint_m=[23.0, 23.0], age=0.8, bevel=0.008, strict=False,
        extra=dict(industry="colliery", cargo={"produces": ["coal"]}),
        cam={"far": dict(shot=(170.0, 135.0, 1.4, 40.0), target=(0, 0, 4.0)), "near": dict(shot=(46.0, 85.0, 2.0, 30.0), target=(-1.0, -4.0, 4.0))},
        notes="Small colliery of about 1905 on 3 x 3 tiles: timber headframe over the shaft with two sheave wheels, the pit bank deck at 4.4 m with tubs, "
              "winding engine house (brick, round-headed windows, the ropes entering its gable), boiler house with a corrugated roof and the firing "
              "doors open (one firing door glows: emit_hearth, anchor light_firing), a 24 m round brick chimney, screens of corrugated iron on timber "
              "trestles over the colliery's own siding (along X at y = -6.2, rail top about 0.3 m, a buffer stop at the -X end, running out at the +X "
              "edge) with two loaded wagons under the chutes and an empty one, a spoil tip at the back right fed by a tub way on trestles, a lamp room "
              "and office by the siding, pit props, land-sale coal with a coal cart. Moving parts: two rotor parts sharing the mesh "
              "industry_colliery_sheave, each turning about +X (axis) at 'at'; their 'spin' (+1 / -1) says which way, because one cage rises while "
              "the other falls. Anchors: chimney_a (the main stack), chimney_b (the office fire), steam_a (the winding engine's exhaust, puffs while "
              "winding), steam_b (the boilers' safety valve), light_firing, door, loading_a / loading_b (chute mouths over the wagons), dust_screens."
              + _N),
}

import power  # noqa: E402

ASSETS["industry_power_station"] = dict(
    build=power.build, category="building", footprint=[3, 3], footprint_m=[23.0, 23.0], age=0.7, bevel=0.008, strict=False,
    extra=dict(industry="power_station", cargo={"accepts": ["coal"]}),
    cam={"far": dict(shot=(170.0, 135.0, 1.4, 40.0), target=(0, 0, 4.5)), "near": dict(shot=(50.0, 85.0, 2.0, 30.0), target=(-5.0, -5.0, 4.5))},
    notes="Municipal electricity works of about 1905 on 3 x 3 tiles: a generating hall of red brick with buff bands (gable to the street, great doors, "
          "a big round-headed window, round-headed windows between pilasters, a glazed lantern on the ridge), a boiler house with a louvred ridge "
          "ventilator, two round brick chimneys of 28 and 31 m, a coal siding along the front (y = -9.4, rail top about 0.3 m, a buffer stop at the -X "
          "end, running out at the +X edge) with two loaded wagons over the hopper, a bucket elevator in a corrugated-iron tower and a covered "
          "gantry into the boiler house, brick coal staithes heaped with coal, a timber natural-draught cooling tower over its pond at the back left, a "
          "fenced transformer compound with an H-pole of insulators and a switch house at the back right, a setted forecourt with a gas lamp and a "
          "cable drum on a handcart. No moving parts. Anchors: chimney_a, chimney_b (smoke, heavy and continuous), steam_a (the engines' exhaust on "
          "the hall roof), steam_b / steam_c (the cooling tower: a big plume all the time), soot_boilers, light_firing (a firing door glowing, "
          "emit_hearth), door (the hall's great doors)." + _N)

import farm  # noqa: E402

ASSETS["industry_farm"] = dict(
    build=farm.build, category="building", footprint=[2, 2], footprint_m=[15.0, 15.0], age=0.75, bevel=0.008, strict=False,
    extra=dict(industry="farm", cargo={"produces": ["grain"]}),
    cam={"far": dict(shot=(140.0, 135.0, 1.4, 40.0), target=(0, 0, 2.5)), "near": dict(shot=(36.0, 85.0, 2.0, 30.0), target=(0.0, -2.0, 2.0))},
    notes="Arable farm yard of about 1905 on 2 x 2 tiles: a tarred weatherboarded barn on a brick plinth under an old half-hipped clay roof with a "
          "midstrey porch (great doors folded back, the threshing floor inside), an open-fronted cart shed with two carts, a round corn rick on "
          "staddle stones with a thatched cone and a long hipped rick half used, a weatherboarded granary on nine staddle stones with its steps "
          "stopping short, sacks of grain at their foot and on a cart in the yard, a pump and stone trough, a hen house on iron wheels, a muck "
          "heap with a fork in it, a yard of mud and straw with ruts and puddles, a post-and-rail fence along the lane with the field gate standing "
          "open. No farmhouse: place farmhouse_a beside it. No moving parts, no chimneys. Anchors: door (the barn porch), door_b (the granary "
          "steps), pump, hens (where the engine's hens should scratch about)." + _N)

import mill  # noqa: E402

ASSETS["industry_flour_mill"] = dict(
    build=mill.build, category="building", footprint=[2, 2], footprint_m=[15.0, 15.0], age=0.65, bevel=0.008, strict=False,
    extra=dict(industry="flour_mill", cargo={"accepts": ["grain"], "produces": ["flour"]}),
    cam={"far": dict(shot=(150.0, 135.0, 1.4, 40.0), target=(0, 0, 6.0)), "near": dict(shot=(42.0, 85.0, 2.0, 28.0), target=(-2.0, -3.0, 4.0))},
    notes="Steam roller mill of about 1905 on 2 x 2 tiles: five floors of red brick with buff bands at every floor (eaves 15.4 m), segmental-arched "
          "iron windows, iron tie plates, a slate roof, a weatherboarded lucam on the front wall with the loading doors stacked below it (some "
          "open, dusted with flour) and a sack of grain hanging on the hoist rope (anchor hoist), the cart door under a floury canopy, an engine and "
          "boiler wing to the east and a 23 m square brick chimney behind it, a setted yard with a cart of grain sacks under the hoist, flour sacks "
          "on a sack barrow, flour dust lying pale on the setts (slot m_flour), a brick wall along the west side. No moving parts. Anchors: "
          "chimney_a (smoke), steam_a (the engine's exhaust), door (the cart door), hoist." + _N)
