"""Every asset the civic area exports: id -> how to build it, its category, footprint, cameras and notes for the importer.
The registry lines for content/objects.wbreg are in REGISTRY (world appends them)."""
import b1880
import b1905
import b1930
import b1965
import b1995
import b2040

_N = (" Front (street side) to -Y. Vertex colour RGB is the tint (multiplies base colour); vertex alpha carries paint codes "
      "(docs/art/town-colour.md 3): the sidecar's paint era picks the palette.")

ASSETS = {}

ASSETS["civic_1880_townhall_a"] = dict(
    build=b1880.build_townhall, category="building", footprint=[4, 3], footprint_m=[31.0, 23.0], age=0.65, budget=60000,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 40.0), target=(0, 0, 9.0)), "near": dict(shot=(70.0, 85.0, 2.2, 32.0), target=(0, -6.0, 10.0))},
    notes="Town hall of about 1879 on 4 x 3 tiles: a two-storey main range between two gabled wings, a clock tower in the middle of the front "
          "(clock dials on four sides at 23 m, belfry, verdigris pavilion cap; vane tip about 40 m), the assembly hall behind, a railed forecourt. "
          "Anchors: door (tower door), bell (belfry), vane, chimney_a, chimney_b, light_0, light_1 (lamp standards)." + _N)

ASSETS["market_1880_hall_a"] = dict(
    build=b1880.build_market_hall, category="building", footprint=[4, 3], footprint_m=[31.0, 23.0], age=0.7, budget=72000,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 40.0), target=(0, 0, 6.0)), "near": dict(shot=(70.0, 85.0, 2.2, 34.0), target=(0, -4.0, 7.0))},
    notes="Covered market hall of 1878 on 4 x 3 tiles: a two-storey front range of six shops either side of a tall gabled entrance with a great round "
          "arch (open; the passage leads to a dark hall), a clock and the hall's name over it; behind, aisles and a raised nave with patent glazing "
          "bands and a louvred lantern on the ridge. Anchors: door (the arch), door_b (back), chimney_a, chimney_b." + _N)

ASSETS["civic_1885_chapel_a"] = dict(
    build=b1880.build_chapel, category="building", footprint=[2, 3], footprint_m=[15.0, 23.0], age=0.7, budget=45000,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 40.0), target=(0, 0, 6.0)), "near": dict(shot=(60.0, 85.0, 2.2, 32.0), target=(0, -6.0, 7.0))},
    notes="Nonconformist chapel of 1884 on 2 x 3 tiles: a pale sandstone classical front with four giant pilasters and a pediment to the street, "
          "brick sides with two tiers of arched windows, a shallow slate roof, a vestry behind, steps, railings and a lamp in front. "
          "Anchors: door, door_b (the two front doors at the foot of the steps), chimney_a (vestry)." + _N)

ASSETS["warehouse_1880_quay_a"] = dict(
    build=b1880.build_warehouse, category="building", footprint=[3, 2], footprint_m=[23.0, 15.0], age=0.8, budget=60000,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 40.0), target=(0, 0, 8.0)), "near": dict(shot=(60.0, 85.0, 2.2, 32.0), target=(0, -4.0, 9.0))},
    notes="Corn warehouse of the 1870s on 3 x 2 tiles, front (-Y) to the quay or river: five storeys of sooty brick, three stacks of loading doors "
          "under timber lucams that break the eaves, cat-heads with chains and hooks, small iron windows, a slate roof with ridge ventilators, the "
          "merchant's name painted on the +X gable, sacks and a barrow on the setts. Anchors: door, hoist_0..2 (the hooks' pulleys, for a moving "
          "sack later)." + _N)

ASSETS["school_1895_board_a"] = dict(
    build=b1880.build_board_school, category="building", footprint=[4, 3], footprint_m=[31.0, 23.0], age=0.7, budget=60000,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 40.0), target=(0, 0, 6.0)), "near": dict(shot=(65.0, 85.0, 2.2, 32.0), target=(0, -3.0, 7.0))},
    notes="Board school of 1895 on 4 x 3 tiles: a two-storey red-brick range with three tall gables to the playground (great many-paned windows), "
          "a steep slate roof with a white bell turret, porches at both ends, a walled asphalt playground in front with railings and a shelter, a "
          "lavatory block behind. Anchors: door, door_b (the porches), bell, chimney_a..d, light_0." + _N)

ASSETS["bank_1890_a"] = dict(
    build=b1880.build_bank, category="building", footprint=[2, 2], footprint_m=[15.0, 15.0], age=0.55, budget=55000, strict=False,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 40.0), target=(0, 0, 7.0)), "near": dict(shot=(55.0, 85.0, 2.2, 32.0), target=(-2.0, -4.0, 8.0))},
    notes="Country bank of 1888 on 2 x 2 tiles at a street corner (the corner at -X/-Y; front -Y, side street -X): a sandstone palazzo of three "
          "storeys, round-arched banking hall windows, a portico of two columns at the door with the bank's name, a balustrade, and a corner pavilion "
          "under a green copper dome with a lantern (top about 21 m). The +X wall stands on the tile edge as a party wall (strict=False). "
          "Anchors: door, chimney_a, chimney_b, light_0." + _N)

ASSETS["cemetery_1870_a"] = dict(
    build=b1880.build_cemetery, category="building", footprint=[6, 6], footprint_m=[47.0, 47.0], age=0.75, budget=70000,
    cam={"far": dict(shot=(170.0, 85.0, 2.4, 42.0), target=(0, 0, 3.0)), "near": dict(shot=(75.0, 85.0, 2.2, 34.0), target=(0, -6.0, 5.0))},
    notes="Municipal cemetery of about 1868 on 6 x 6 tiles at the town's edge, front (-Y) to the road: a lychgate in railings, a gravel avenue to twin "
          "Gothic chapels joined by a carriage arch under a tower and broach spire (tip about 23 m), a lodge by the gate, rubble walls, about two hundred "
          "graves. The ground inside is the map's own grass. Anchors: door (the lychgate), bell, chimney_a (lodge), tree_0..12 (plant yews, limes, "
          "holly there)." + _N)

ASSETS["park_1890_bandstand_a"] = dict(
    build=b1880.build_bandstand, category="building", footprint=[3, 3], footprint_m=[23.0, 23.0], age=0.5, budget=40000,
    cam={"far": dict(shot=(120.0, 85.0, 2.4, 42.0), target=(0, 0, 2.0)), "near": dict(shot=(40.0, 85.0, 2.2, 34.0), target=(0, -2.0, 3.0))},
    notes="Cast-iron bandstand of the 1890s on 3 x 3 tiles, inside a park: an octagon on a brick plinth with steps to -Y, eight columns, a railing, "
          "an ogee roof of painted zinc panels (two paint groups: trim and canvas, so each park has its own pair), a ring of gravel, a ring of "
          "bedding and seven benches. The ground outside the gravel ring is the map's. Anchors: stage (band), door, bench_0..6." + _N)

ASSETS["brewery_1880_a"] = dict(
    build=b1880.build_brewery, category="building", footprint=[4, 3], footprint_m=[31.0, 23.0], age=0.8, budget=60000,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 40.0), target=(0, 0, 9.0)), "near": dict(shot=(70.0, 85.0, 2.2, 32.0), target=(0, -3.0, 9.0))},
    notes="Tower brewery of the 1880s on 4 x 3 tiles, front (-Y) to the road: a six-storey brewhouse tower with a louvred lantern and the brewer's "
          "name painted on it, a 32 m round chimney, a malt kiln with a white cowl, a fermenting range with a ridge vent, a walled yard of setts with "
          "iron gates and casks. Anchors: chimney_a (smoke), steam_a (tower lantern), steam_b (ridge vent), smoke_kiln (kiln cowl), door." + _N)

ASSETS["ground_1910_football_a"] = dict(
    build=b1880.build_football_ground, category="building", footprint=[13, 9], footprint_m=[103.0, 71.0], age=0.65, budget=60000,
    cam={"far": dict(shot=(230.0, 85.0, 2.4, 42.0), target=(0, -2.0, 2.0)), "near": dict(shot=(90.0, 85.0, 2.2, 32.0), target=(0, -26.0, 3.0))},
    notes="Town football ground of about 1906 on 13 x 9 tiles at the town's edge, front (-Y) to the road: a striped pitch with white lines and goals, "
          "a main stand along -Y (brick back with turnstiles to the road, a timber seating rake, a corrugated roof with a clock gable and a flag), "
          "cinder terraces with crush barriers on the other three sides. Anchors: door (turnstiles)." + _N)

ASSETS["pub_1935_roadhouse_a"] = dict(
    build=b1930.build_roadhouse, category="building", footprint=[3, 3], footprint_m=[23.0, 23.0], age=0.5, budget=60000,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 40.0), target=(0, 0, 4.0)), "near": dict(shot=(55.0, 85.0, 2.2, 32.0), target=(0, -1.0, 4.5))},
    notes="Roadhouse pub of 1934 on 3 x 3 tiles, on a main road (front -Y): brewers' Tudor, brick below and render with black timber framing above "
          "(render is the paint group 'render'), two jettied gables with bargeboards and canted bays, a hipped red clay roof with clustered chimneys, a "
          "porch, a tarmac car park with white bays, a sign on a post. Anchors: door, chimney_a, chimney_b." + _N)

ASSETS["fire_1935_a"] = dict(
    build=b1930.build_fire_station, category="building", footprint=[2, 2], footprint_m=[15.0, 15.0], age=0.5, budget=40000,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 40.0), target=(0, 0, 5.0)), "near": dict(shot=(50.0, 85.0, 2.2, 32.0), target=(0, -2.0, 5.0))},
    notes="Fire station of 1936 on 2 x 2 tiles, on a main road (front -Y): brick with stone bands, three folding engine-house doors (paint group "
          "'garage', red by default), steel window bands, a flat roof, a 17 m hose tower with louvres and a flag, a concrete apron with a yellow box. "
          "Anchors: door, bell." + _N)

ASSETS["store_1930_dept_a"] = dict(
    build=b1930.build_department_store, category="building", footprint=[4, 2], footprint_m=[32.0, 15.0], age=0.45, budget=60000, strict=False,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 40.0), target=(0, 0, 8.0)), "near": dict(shot=(60.0, 85.0, 2.2, 32.0), target=(0, -6.0, 8.0))},
    notes="Department store of 1931 on 4 x 2 tiles on the high street (front -Y): four storeys of cream faience (paint group 'tile') with green "
          "spandrels ('accent'), bronze windows, a stepped central tower with the name and a flag, a canopy over the footway (lamps under it on "
          "emit_window), display windows. The side walls stand on the tile edges as party walls (strict=False). Anchors: door." + _N)

ASSETS["baths_1935_lido_a"] = dict(
    build=b1930.build_lido, category="building", footprint=[5, 4], footprint_m=[39.0, 31.0], age=0.45, budget=50000,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 42.0), target=(0, 0, 1.0)), "near": dict(shot=(60.0, 85.0, 2.2, 34.0), target=(0, -6.0, 2.0))},
    notes="Open-air lido of 1937 on 5 x 4 tiles (front -Y to the road): a white rendered entrance block with a glazed drum, a flag and the name, "
          "a turquoise pool (slot nosnow_pool_water: glossy, colour from the vertex tint) with lane floats, a cascade fountain and a diving stage, "
          "pale terraces, rows of changing cubicles with doors in many colours (paint group 'door', units 1..7), deck chairs and towels. "
          "Anchors: door, fountain (spray)." + _N)

ASSETS["school_1935_a"] = dict(
    build=b1930.build_school_1935, category="building", footprint=[5, 3], footprint_m=[39.0, 23.0], age=0.45, budget=60000,
    cam={"far": dict(shot=(160.0, 85.0, 2.4, 40.0), target=(0, 0, 3.0)), "near": dict(shot=(60.0, 85.0, 2.2, 32.0), target=(-8.0, -2.0, 3.0))},
    notes="County elementary school of 1935 on 5 x 3 tiles (front -Y over its playground): a tall assembly hall with a lead clock turret and the "
          "name, single-storey classroom wings with walls of steel casements, a veranda canopy (paint group 'accent'), hipped red clay roofs, a "
          "tarmac playground with white lines, railings and a bicycle shed. Anchors: door, bell." + _N)

ASSETS["pub_1965_estate_a"] = dict(
    build=b1965.build_estate_pub, category="building", footprint=[2, 2], footprint_m=[15.0, 15.0], age=0.5, budget=40000,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 40.0), target=(0, 0, 2.5)), "near": dict(shot=(45.0, 85.0, 2.2, 32.0), target=(0, -3.0, 2.5))},
    notes="Estate pub of 1966 on 2 x 2 tiles (front -Y to the road): low brick with a monopitch felt roof, a deep brown fascia (paint group "
          "'fascia') with the name, picture windows, an off-licence door, a lit box sign on a pole (emit_shop face), a car park. Anchors: door." + _N)

ASSETS["church_1965_a"] = dict(
    build=b1965.build_church_1965, category="building", footprint=[3, 3], footprint_m=[23.0, 23.0], age=0.45, budget=40000,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 40.0), target=(0, 0, 7.0)), "near": dict(shot=(60.0, 85.0, 2.2, 32.0), target=(0, -4.0, 7.0))},
    notes="Modern parish church of 1964 on 3 x 3 tiles (front -Y): an A-frame copper roof down to low brick walls, a front gable of coloured glass "
          "in a concrete grid, a separate board-marked concrete campanile with a bell and a cross (23 m). Anchors: door, bell, tree_0..3." + _N)

ASSETS["baths_1968_a"] = dict(
    build=b1965.build_baths_1968, category="building", footprint=[5, 3], footprint_m=[39.0, 23.0], age=0.5, budget=50000,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 40.0), target=(0, 0, 4.0)), "near": dict(shot=(60.0, 85.0, 2.2, 32.0), target=(-6.0, -6.0, 4.0))},
    notes="Swimming baths of 1968 on 5 x 3 tiles (front -Y): a pool hall under a folded-plate concrete roof of eight V-folds, glazed long sides, a "
          "brick entrance block with orange and white panels (paint group 'panel_a') and the name, a boiler stack. Anchors: door, chimney_a." + _N)

ASSETS["school_1965_a"] = dict(
    build=b1965.build_school_1965, category="building", footprint=[6, 4], footprint_m=[47.0, 31.0], age=0.5, budget=50000,
    cam={"far": dict(shot=(170.0, 85.0, 2.4, 40.0), target=(0, 0, 3.0)), "near": dict(shot=(70.0, 85.0, 2.2, 32.0), target=(-4.0, 2.0, 4.0))},
    notes="System-built comprehensive school of 1963 on 6 x 4 tiles (front -Y): a two-storey teaching block with ribbon windows and bands of coloured "
          "panels (paint groups 'panel_a', 'panel_b'), rooflights, an entrance link with a canopy, a sports hall in profiled sheeting, a tarmac "
          "playground with white and yellow courts, a car park, a bicycle shelter, a weldmesh fence. Anchors: door." + _N)

ASSETS["unit_1965_light_a"] = dict(
    build=b1965.build_light_unit, category="building", footprint=[4, 3], footprint_m=[31.0, 23.0], age=0.55, budget=40000,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 40.0), target=(0, 0, 3.0)), "near": dict(shot=(55.0, 85.0, 2.2, 32.0), target=(-4.0, -5.0, 3.0))},
    notes="Light-industrial unit of about 1970 on 4 x 3 tiles (front -Y to the estate road): a portal shed in profiled sheeting with rooflight "
          "strips, two roller shutters (paint group 'garage'), a two-storey brick office with a coloured fascia ('fascia') and a firm's name, a "
          "concrete yard with bays, a skip, pallets. Anchors: door, forklift." + _N)

ASSETS["retail_1995_shed_a"] = dict(
    build=b1995.build_retail_shed, category="building", footprint=[10, 8], footprint_m=[79.0, 63.0], age=0.35, budget=50000,
    cam={"far": dict(shot=(260.0, 85.0, 2.6, 42.0), target=(0, 0, 3.0)), "near": dict(shot=(90.0, 85.0, 2.2, 32.0), target=(0, -10.0, 4.0))},
    notes="Big-box DIY and garden store of 1996 on 10 x 8 tiles on the ring road (front -Y): a clad shed with a band in the brand's colour (paint "
          "group 'panel_a'), a glazed entrance pod with a canopy and the name, a garden centre yard of plants in colour, a car park of about 150 bays "
          "with planted islands, trolley shelters, lighting columns and a pylon sign. Anchors: door, tree_0.. (plant trees in the islands), light_0..3." + _N)

ASSETS["office_1998_park_a"] = dict(
    build=b1995.build_office_park, category="building", footprint=[4, 3], footprint_m=[31.0, 23.0], age=0.3, budget=50000,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 40.0), target=(0, 0, 5.0)), "near": dict(shot=(55.0, 85.0, 2.2, 32.0), target=(0, -3.0, 6.0))},
    notes="Business-park office of 1998 on 4 x 3 tiles (front -Y): brick ground floor, two floors of blue-green glass bands with white render "
          "(paint group 'accent'), a glazed atrium, a curved standing-seam roof oversailing on brackets, a car park with planted squares. "
          "Anchors: door, tree_0..4." + _N)

ASSETS["school_2025_a"] = dict(
    build=b2040.build_school_2025, category="building", footprint=[5, 4], footprint_m=[39.0, 31.0], age=0.25, budget=50000,
    cam={"far": dict(shot=(160.0, 85.0, 2.4, 40.0), target=(0, 0, 3.0)), "near": dict(shot=(60.0, 85.0, 2.2, 32.0), target=(4.0, -3.0, 4.0))},
    notes="Primary school of 2024 on 5 x 4 tiles (front -Y): pale brick and timber boarding with coloured window surrounds (paint groups 'panel_a', "
          "'panel_b', units 1..7), a solar monopitch roof, a glazed hall under a planted timber canopy with the name, a green games court with "
          "coloured lines in a fence ('iron'), a rain garden. Anchors: door, tree_0..3." + _N)

ASSETS["farm_2040_vertical_a"] = dict(
    build=b2040.build_vertical_farm, category="building", footprint=[3, 3], footprint_m=[23.0, 23.0], age=0.15, budget=50000,
    cam={"far": dict(shot=(180.0, 85.0, 2.4, 40.0), target=(0, 0, 18.0)), "near": dict(shot=(70.0, 85.0, 2.2, 32.0), target=(0, -6.0, 14.0))},
    notes="Vertical farm of 2041 on 3 x 3 tiles (front -Y): a 46 m glass tower whose twelve growing floors glow magenta behind the glass (emit_room "
          "tinted; lit by day too), white concrete slab edges and corners, timber fins on two faces, a timber base with a shop and a loading bay, "
          "air handlers and solar on the crown. Anchors: door." + _N)

ASSETS["data_2045_hall_a"] = dict(
    build=b2040.build_data_hall, category="building", footprint=[6, 4], footprint_m=[47.0, 31.0], age=0.15, budget=50000,
    cam={"far": dict(shot=(170.0, 85.0, 2.4, 40.0), target=(0, 0, 4.0)), "near": dict(shot=(60.0, 85.0, 2.2, 32.0), target=(-8.0, -6.0, 5.0))},
    notes="Data hall of 2045 on 6 x 4 tiles (front -Y): a long pale ribbed box (paint group 'panel_a'), an office end in dark glass, dry coolers with "
          "fans on the roof (spin them: anchor-free, the grilles are geometry), half the roof planted, a fenced substation, a car park under solar "
          "canopies with charging posts. Anchors: door." + _N)

ASSETS["library_2035_a"] = dict(
    build=b2040.build_library_2035, category="building", footprint=[3, 3], footprint_m=[23.0, 23.0], age=0.15, budget=40000,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 40.0), target=(0, 0, 5.0)), "near": dict(shot=(55.0, 85.0, 2.2, 32.0), target=(0, -6.0, 5.0))},
    notes="Public library of 2036 on 3 x 3 tiles (front -Y to the square): timber and glass, a great reading-room window behind glulam fins, a "
          "planted sawtooth roof with glazed north lights (warm lit ceilings behind them), white concrete seating steps, terrace tables. "
          "Anchors: door, tree_0..3." + _N)

ASSETS["house_1880_villa_a"] = dict(
    build=b1880.build_villa, category="building", footprint=[2, 2], footprint_m=[15.0, 15.0], age=0.6, budget=45000,
    cam={"far": dict(shot=(120.0, 85.0, 2.4, 40.0), target=(0, 0, 5.0)), "near": dict(shot=(45.0, 85.0, 2.2, 32.0), target=(-1.0, -3.0, 5.0))},
    notes="Detached villa of about 1872 on 2 x 2 tiles (front -Y): polychrome brick, a street gable with painted fretted bargeboards over a "
          "two-storey canted bay, a slim corner tower with a pyramid roof, a porch on columns, a glass conservatory on -X, a walled garden with "
          "railings and a gravel drive. Anchors: door, chimney_a, chimney_b, tree_0..2." + _N)

ASSETS["flats_1900_mansion_a"] = dict(
    build=b1880.build_mansion_flats, category="building", footprint=[4, 2], footprint_m=[32.0, 15.0], age=0.7, budget=60000, strict=False,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 40.0), target=(0, 0, 9.0)), "near": dict(shot=(60.0, 85.0, 2.2, 32.0), target=(0, -4.0, 10.0))},
    notes="Mansion flats of 1899 on 4 x 2 tiles (front -Y; side walls are party walls on the tile edges, strict=False): five storeys of red brick "
          "and terracotta, three full-height canted bay stacks rising to shaped Dutch gables, iron balconies between (paint group 'iron'), two "
          "stone-framed entrances, a slate roof with rows of stacks, area railings. Anchors: door, door_b, chimney_a..d." + _N)

ASSETS["almshouse_1860_a"] = dict(
    build=b1880.build_almshouses, category="building", footprint=[4, 2], footprint_m=[31.0, 15.0], age=0.7, budget=45000,
    cam={"far": dict(shot=(130.0, 85.0, 2.4, 40.0), target=(0, 0, 3.0)), "near": dict(shot=(50.0, 85.0, 2.2, 32.0), target=(0, -2.0, 3.5))},
    notes="Almshouses of 1862 on 4 x 2 tiles (front -Y): eight Tudor-Gothic dwellings of rubble stone with attics, steep clay roofs with gabled "
          "dormers, clustered stacks, a central gabled hall with a bellcote, a blue-and-gilt clock and the founder's painted arms, doors in many "
          "colours, front gardens of bedding behind a low wall, a pump. Anchors: door, bell, chimney_a..d." + _N)

ASSETS["hotel_1890_station_a"] = dict(
    build=b1905.build_station_hotel, category="building", footprint=[4, 3], footprint_m=[31.0, 23.0], age=0.7, budget=60000,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 40.0), target=(0, 0, 10.0)), "near": dict(shot=(65.0, 85.0, 2.2, 32.0), target=(0, -6.0, 11.0))},
    notes="Railway hotel of 1888 on 4 x 3 tiles on the station square (front -Y): four storeys of red brick with pale stone over a stone ground "
          "floor, slate mansards with pedimented dormers, three pavilion roofs with zinc tops and iron cresting ('iron'), a glazed porte-cochere "
          "with the name, tall stacks, a flag, lamps. Anchors: door, chimney_a..d, light_0, light_1." + _N)

ASSETS["post_1905_a"] = dict(
    build=b1905.build_post_office, category="building", footprint=[2, 2], footprint_m=[15.0, 15.0], age=0.55, budget=45000, strict=False,
    cam={"far": dict(shot=(130.0, 85.0, 2.4, 40.0), target=(0, 0, 7.0)), "near": dict(shot=(50.0, 85.0, 2.2, 32.0), target=(-3.0, -4.0, 7.0))},
    notes="Head post office of 1906 on 2 x 2 tiles at a street corner (corner -X/-Y; the +X wall a party wall, strict=False): banded red brick and "
          "white stone, a stone ground floor of round-arched windows, a canted corner door under an open cupola with a copper dome, a balustrade, "
          "a red pillar box by the door. Anchors: door." + _N)

ASSETS["library_1905_a"] = dict(
    build=b1905.build_library, category="building", footprint=[3, 2], footprint_m=[23.0, 15.0], age=0.55, budget=45000,
    cam={"far": dict(shot=(130.0, 85.0, 2.4, 40.0), target=(0, 0, 6.0)), "near": dict(shot=(55.0, 85.0, 2.2, 32.0), target=(0, -4.0, 6.0))},
    notes="Free library of 1905 on 3 x 2 tiles (front -Y): one tall storey of red brick and white stone, a stone entrance bay with paired columns, "
          "a segmental pediment with the name and a copper dome on a drum, tall round-headed reading-room windows, a glazed roof lantern, steps "
          "and lamps. Anchors: door, light_0, light_1." + _N)

ASSETS["police_1890_a"] = dict(
    build=b1905.build_police_station, category="building", footprint=[2, 2], footprint_m=[15.0, 15.0], age=0.65, budget=40000,
    cam={"far": dict(shot=(130.0, 85.0, 2.4, 40.0), target=(0, 0, 5.0)), "near": dict(shot=(45.0, 85.0, 2.2, 32.0), target=(0, -4.0, 4.0))},
    notes="Police station of 1891 on 2 x 2 tiles (front -Y): red brick with stone bands, a street gable, a stone doorcase with the blue lamp "
          "(emit_window, anchor light_blue: lit at dusk), a single-storey cell block with barred windows, a walled yard with a van gate, a "
          "noticeboard. Anchors: door, light_blue." + _N)

ASSETS["leisure_1995_a"] = dict(
    build=b1995.build_leisure_centre, category="building", footprint=[5, 4], footprint_m=[39.0, 31.0], age=0.3, budget=40000,
    cam={"far": dict(shot=(160.0, 85.0, 2.4, 40.0), target=(0, 0, 4.0)), "near": dict(shot=(60.0, 85.0, 2.2, 32.0), target=(0, -4.0, 4.0))},
    notes="Leisure centre of 1994 on 5 x 4 tiles (front -Y): a pool hall under a curved standing-seam roof with a glass front on yellow mullions "
          "('accent'), a sports hall in profiled cladding with a blue band ('panel_a', 'panel_b'), a glazed entrance drum under a red canopy, the "
          "name on a blue-and-yellow panel, red brick paving, bollards, a car park. Anchors: door, tree_0..3." + _N)

ASSETS["health_1970_a"] = dict(
    build=b1965.build_health_centre, category="building", footprint=[2, 2], footprint_m=[15.0, 15.0], age=0.45, budget=25000,
    cam={"far": dict(shot=(120.0, 85.0, 2.4, 40.0), target=(0, 0, 2.0)), "near": dict(shot=(40.0, 85.0, 2.2, 32.0), target=(0, -3.0, 2.0))},
    notes="Health centre of 1972 on 2 x 2 tiles (front -Y): one storey of brown brick under a deep fascia of teal panels ('panel_a') with the name, "
          "ribbon windows, a flat roof with a plant room, a concrete canopy over the entrance with a ramp, planters, a car park with an ambulance "
          "bay. Anchors: door." + _N)

ASSETS["hospital_1902_a"] = dict(
    build=b1905.build_cottage_hospital, category="building", footprint=[4, 3], footprint_m=[31.0, 23.0], age=0.55, budget=45000,
    cam={"far": dict(shot=(150.0, 85.0, 2.4, 40.0), target=(0, 0, 4.0)), "near": dict(shot=(60.0, 85.0, 2.2, 32.0), target=(-6.0, -3.0, 4.0))},
    notes="Cottage hospital of 1902 on 4 x 3 tiles (front -Y): Arts and Crafts, roughcast ('render') over a brick plinth, a two-storey centre "
          "under a hipped clay roof with a white cupola, single-storey ward wings with tall sashes and glazed verandas with beds wheeled out, a "
          "lawn, a drive, a flag. Anchors: door, chimney_a, chimney_b, bell, tree_0..3." + _N)

# content/objects.wbreg lines (world appends them; site keys per world's ObjectType::site)
REGISTRY = {
    "civic_1880_townhall_a": "object civic_1880_townhall_a building footprint 4 3 height 40 population 30 accept 60 40 class 3 plot centre site square years 1860 1917 per 5000 keep",
    "market_1880_hall_a": "object market_1880_hall_a building footprint 4 3 height 17 population 20 accept 80 30 accepts flour 60 accepts goods 60 class 2 plot centre site square years 1860 1917 per 3000 keep",
    "civic_1885_chapel_a": "object civic_1885_chapel_a building footprint 2 3 height 16 population 0 accept 20 6 class 2 plot housing years 1850 1917 per 2500 keep",
    "warehouse_1880_quay_a": "object warehouse_1880_quay_a building footprint 3 2 height 23 population 20 accept 8 6 accepts grain 40 accepts goods 30 class 3 plot industry site water years 1850 1917 keep",
    "school_1895_board_a": "object school_1895_board_a building footprint 4 3 height 18 population 12 accept 30 10 class 2 plot housing years 1870 1917 per 3000 keep",
    "bank_1890_a": "object bank_1890_a building footprint 2 2 height 21 population 12 accept 40 40 accepts goods 20 class 3 plot centre site corner years 1860 1917 per 4000 keep",
    "cemetery_1870_a": "object cemetery_1870_a building footprint 6 6 height 23 population 2 accept 4 2 class 1 site edge years 1850 1917 per 6000 keep",
    "park_1890_bandstand_a": "object park_1890_bandstand_a building footprint 3 3 height 9 population 0 accept 6 0 class 1 site green years 1870 1917 per 4000 keep",
    "brewery_1880_a": "object brewery_1880_a building footprint 4 3 height 32 population 40 accept 10 8 accepts grain 60 class 3 plot industry site edge years 1850 1917 per 6000 keep",
    "ground_1910_football_a": "object ground_1910_football_a building footprint 13 9 height 11 population 4 accept 20 4 class 1 site edge years 1880 0 per 8000 keep",
    "pub_1935_roadhouse_a": "object pub_1935_roadhouse_a building footprint 3 3 height 13 population 6 accept 30 8 accepts goods 20 class 2 plot centre years 1925 1949 per 4000 main_road keep",
    "fire_1935_a": "object fire_1935_a building footprint 2 2 height 18 population 8 accept 10 6 class 2 plot centre years 1925 1949 per 6000 main_road keep",
    "store_1930_dept_a": "object store_1930_dept_a building footprint 4 2 height 23 population 30 accept 80 30 accepts goods 100 accepts flour 20 class 3 plot centre years 1920 1949 per 8000 keep",
    "baths_1935_lido_a": "object baths_1935_lido_a building footprint 5 4 height 11 population 4 accept 30 4 class 1 site green years 1925 1949 per 8000 keep",
    "school_1935_a": "object school_1935_a building footprint 5 3 height 14 population 12 accept 30 10 class 1 plot housing years 1920 1949 per 4000 keep",
    "pub_1965_estate_a": "object pub_1965_estate_a building footprint 2 2 height 6 population 4 accept 25 6 accepts goods 20 class 1 plot centre years 1955 1989 per 3000 main_road keep",
    "church_1965_a": "object church_1965_a building footprint 3 3 height 23 population 0 accept 15 4 class 1 plot housing years 1955 1989 per 6000 keep",
    "baths_1968_a": "object baths_1968_a building footprint 5 3 height 10 population 6 accept 40 6 class 2 plot centre years 1960 1989 per 10000 keep",
    "school_1965_a": "object school_1965_a building footprint 6 4 height 9 population 20 accept 40 12 class 2 plot housing years 1955 1989 per 6000 keep",
    "unit_1965_light_a": "object unit_1965_light_a building footprint 4 3 height 8 population 30 accept 10 8 accepts goods 30 accepts steel 20 class 2 plot industry years 1960 1995 per 3000",
    "retail_1995_shed_a": "object retail_1995_shed_a building footprint 10 8 height 10 population 40 accept 60 10 accepts goods 120 accepts planks 60 class 2 plot centre site edge years 1988 0 per 15000 main_road",
    "office_1998_park_a": "object office_1998_park_a building footprint 4 3 height 13 population 80 accept 50 50 accepts goods 20 accepts paper 30 class 3 plot industry years 1988 2029 per 3000",
    "school_2025_a": "object school_2025_a building footprint 5 4 height 10 population 14 accept 30 10 class 2 plot housing years 2010 0 per 5000 keep",
    "farm_2040_vertical_a": "object farm_2040_vertical_a building footprint 3 3 height 49 population 40 accept 20 10 accepts goods 20 class 4 plot industry years 2035 0 per 15000",
    "data_2045_hall_a": "object data_2045_hall_a building footprint 6 4 height 11 population 15 accept 10 30 class 2 plot industry site edge years 2030 0 per 20000",
    "library_2035_a": "object library_2035_a building footprint 3 3 height 11 population 6 accept 40 20 class 2 plot centre years 2030 0 per 8000 keep",
    "house_1880_villa_a": "object house_1880_villa_a building footprint 2 2 height 15 population 7 accept 10 6 class 1 plot housing years 1850 1917",
    "flats_1900_mansion_a": "object flats_1900_mansion_a building footprint 4 2 height 21 population 50 accept 30 15 class 3 plot centre years 1885 1917",
    "hotel_1890_station_a": "object hotel_1890_station_a building footprint 4 3 height 24 population 60 accept 60 30 accepts goods 30 accepts flour 20 class 3 plot station_quarter years 1860 1917 per 8000 keep",
    "post_1905_a": "object post_1905_a building footprint 2 2 height 18 population 15 accept 30 80 class 3 plot centre site corner years 1895 1917 per 6000 keep",
    "library_1905_a": "object library_1905_a building footprint 3 2 height 15 population 4 accept 30 15 class 2 plot centre years 1895 1917 per 6000 keep",
    "police_1890_a": "object police_1890_a building footprint 2 2 height 13 population 10 accept 15 10 class 2 plot centre years 1860 1917 per 5000 keep",
    "leisure_1995_a": "object leisure_1995_a building footprint 5 4 height 10 population 10 accept 40 6 class 2 plot centre years 1985 0 per 15000 keep",
    "health_1970_a": "object health_1970_a building footprint 2 2 height 6 population 12 accept 30 10 class 1 plot housing years 1965 0 per 6000 keep",
    "hospital_1902_a": "object hospital_1902_a building footprint 4 3 height 12 population 20 accept 25 10 class 2 plot housing years 1890 1917 per 8000 keep",
    "almshouse_1860_a": "object almshouse_1860_a building footprint 4 2 height 11 population 12 accept 8 4 class 1 plot housing years 1850 1917 per 6000 keep",
}
