# s4a-art stage b (run inside s4a_art_gen.py, batch "b"): a street of the third age facing one of the second, and the
# concrete viaduct beside the brick one at deck level 1; the works again with the fixes
w("# art (step 4a), stage b: houses of about 1950 and the concrete viaduct, by the review hook `prop` (NOT merged).")
for s_ in ("world towns 0", "world rivers 0", "seed 1", "play", "preset 3", "speed 0", "cam 20 39 -30 30", "wait 30", "tool track"):
    w(s_)
clear(12, 25, 39, 42)
clear(13, 23, 31, 35)
clear(13, 15, 35, 37)
clear(18, 22, 36, 39)
w("tool none")
w("xmouse 4 720")
w("waitsec 3")
south = ["house_semi3_a", "house_row3_a", "house_shop3_a", "house_flats3_a", "house_semi3_b", "house_shop3_a", "house_flats3_b", "house_row3_a", "house_semi3_a",
         "house_terrace2_a", "house_shop2_a", "house_terrace2_b"]
north = ["house_flats3_b", "house_semi3_b", "house_row3_a", "house_shop3_a", "house_townhall2", "house_semi3_a", "house_flats3_a", "house_shop3_a", "house_row3_a",
         "house_shop2_b", "house_terrace2_a", "house_villa2_a"]
for i, n in enumerate(south):
    prop(n, 12.5 + i, 39.5, 90, 0)
for i, n in enumerate(north):
    prop(n, 12.5 + i, 41.5, -90, 0)
# the concrete viaduct at deck level 1 along y 33.5, the brick one beside it along y 31.5
prop("bridge_concrete_head_ramp", 14.0, 33.5, 0, 0)
prop("bridge_concrete_head_ramp", 22.0, 33.5, 180, 0)
for k in range(15, 21):
    prop("bridge_concrete_span", float(k), 33.5, 0, 500)
for k in range(16, 21):
    prop("bridge_concrete_pier_top", float(k), 33.5, 0, 0)
prop("bridge_viaduct_head_ramp", 14.0, 31.5, 0, 0)
prop("bridge_viaduct_head_ramp", 22.0, 31.5, 180, 0)
for k in range(15, 21):
    prop("bridge_viaduct_span", float(k), 31.5, 0, 500)
for k in range(16, 21):
    prop("bridge_viaduct_pier_top", float(k), 31.5, 0, 0)
# the oil well and refinery again
prop("wk_oilwell", *OW)
prop("wk_oilwell_oil_3", *OW)
for (bx, by), p in (((-5.5, 7.0), 9), ((-5.5, -7.5), -6)):
    x, y = at(*OW, (bx, by))
    prop("wk_oilwell_beam", x, y, 0, 702, 0, p)
for m in ("wk_refinery", "wk_refinery_oil_3", "wk_refinery_diesel_3"):
    prop(m, *RF)
shots = [("town3_12", 17.0, 40.5, -30, 12), ("town3_12_b", 19.5, 40.5, 150, 12), ("town3_steep_12", 17.0, 40.5, -90, 12), ("town3_40", 19.0, 39.0, -45, 40),
         ("concrete_12", 18.0, 33.0, -30, 12), ("concrete_12_side", 18.0, 33.0, -80, 12), ("oilwell_12", 14.2, 36.0, -30, 12),
         ("oilwell_steep_12", 14.2, 36.0, -90, 12), ("refinery_12", 20.0, 37.5, -30, 12), ("works_40", 21.0, 37.0, -45, 40)]
