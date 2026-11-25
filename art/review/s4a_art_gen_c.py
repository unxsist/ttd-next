# s4a-art stage c (run inside s4a_art_gen.py, batch "c"): colour-light signals of every kind beside a line, cars, the
# bus and the van on the plateau, the Swift with its coaches, the building site, a tractor
w("# art (step 4a), stage c: colour lights, cars, bus, coach, site, by the review hook `prop` (NOT merged).")
for s_ in ("world towns 0", "world rivers 0", "seed 1", "play", "preset 3", "speed 0", "cam 20 38 -30 30", "wait 30", "tool track"):
    w(s_)
w("xdrag tile:11.5,37.5 tile:28.5,37.5 20")
w("tool track")
clear(12, 28, 39, 42)
w("tool none")
w("xmouse 4 720")
w("waitsec 3")
for i, n in enumerate(("block", "entry", "exit", "combo", "path", "path_oneway")):
    x = 13.0 + i * 1.0
    prop(f"sig_light_{n}", x, 37.5, 180, 0)
    prop(("sig_light_lamp_red", "sig_light_lamp_green", "sig_light_lamp_yellow")[i % 3], x, 37.5, 180, 0)
diesel(24.5, 37.5, "veh_swift_half", (0.9,), "veh_bogie_3axle", (-1.65, 0.0, 1.65), "veh_wheelset_diesel", 0.5)
diesel(24.0, 37.5, "veh_swift_half", (0.9,), "veh_bogie_3axle", (-1.65, 0.0, 1.65), "veh_wheelset_diesel", 0.5, yaw=180)
for i in range(3):
    prop("veh_coach3", 23.5 - i * 0.5, 37.5, 0, "rail")
    for ax in (-2.2, 2.2):
        prop("veh_wheelset_coach", 23.5 - i * 0.5 + ax / T, 37.5, 0, "rail", 47.5)
for i, (n, yaw) in enumerate((("car_1955_a", 0), ("car_1955_b", 180), ("car_1955_c", 0), ("car_1955_d", 90), ("bus_1955", 0), ("van_1955", 180))):
    prop(n, 13.5 + i * 1.3, 40.4 + (0.35 if yaw == 180 else 0.0), yaw, 0)
prop("site3_frame", 22.5, 40.5, 90, 0)
prop("tractor_1955", 24.5, 40.5, 30, 0)
prop("house_shop3_a", 20.5, 41.5, -90, 0)
prop("house_flats3_a", 19.5, 41.5, -90, 0)
shots = [("signals_12", 15.5, 37.6, -150, 12), ("signals_12_b", 15.5, 37.6, -30, 12), ("cars_12", 16.5, 40.5, -30, 12), ("swift_coach_12", 23.0, 37.6, -40, 12),
         ("site_12", 22.0, 40.8, -30, 12), ("c_40", 20.0, 39.0, -45, 40)]
