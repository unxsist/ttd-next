# s4a-art second pass (run inside s4a_art_gen.py, batch "d"): the three diesels each with its train past a Lapwing with
# its coaches; the oil well beside a coal pit and a clay pit; the flats among the semis and shops; colour lights beside a
# semaphore, cars and the bus. Shots at the default 40 tiles and at 12.
w("# art (step 4a), second pass: diesels, oil well, tank wagon, flats, signals, by the review hook `prop` (NOT merged).")
for s_ in ("world towns 0", "world rivers 0", "seed 1", "play", "preset 3", "speed 0", "cam 21 38 -30 30", "wait 30", "tool track"):
    w(s_)
for yy in (34.5, 35.5, 36.5, 37.5):
    w(f"xdrag tile:11.5,{yy} tile:20.5,{yy} 20")
    w(f"xdrag tile:20.5,{yy} tile:30.5,{yy} 20")
w("tool track")
clear(12, 31, 38, 42)
w("tool none")
w("xmouse 4 720")
w("waitsec 3")


def lapwing(x, y):
    prop("veh_express_engine", x, y, 0, "rail")
    for ax in (0.15, -1.95):
        prop("veh_wheelset_express", x + ax / T, y, 0, "rail", 95, 0, 0)
    for ax in (3.02, 2.02):
        prop("veh_wheelset_small", x + ax / T, y, 0, "rail", 46)
    for side, a0, yaw in ((1, math.pi / 2, 0), (-1, 0.0, 180)):
        a = a0 + 0.6
        prop("veh_express_rod", x + (0.15 + 0.28 * math.sin(a)) / T, y + side * 1.0 / T, yaw, "rail", round((0.95 + 0.28 * math.cos(a)) * 100, 2))
    prop("veh_express_tender", x - 0.5, y, 0, "rail")
    for ax in (2.45, 0.0, -2.45):
        prop("veh_wheelset_small", x - 0.5 + ax / T, y, 0, "rail", 46)


def coach(body, x, y):
    prop(body, x, y, 0, "rail")
    for ax in (-2.2, 2.2):
        prop("veh_wheelset_coach", x + ax / T, y, 0, "rail", 47.5)


SWB = ((0.9,), "veh_bogie_3axle", (-1.65, 0.0, 1.65), "veh_wheelset_diesel", 0.5)
GWB = ((0.9,), "veh_bogie_3axle", (-1.7, 0.0, 1.7), "veh_wheelset_diesel_l", 0.56)
# (the drags from x 11.5 laid only lines 34.5 and 37.5 there: the diesels stand on the laid part, x 21 .. 30)
# line 34.5: the Wagtail with two loaded tank wagons, an empty one, two cement hoppers
diesel(25.0, 34.5, "veh_wagtail", (2.05, -2.05), "veh_bogie_2axle", (-1.0, 1.0), "veh_wheelset_diesel", 0.5)
for i, (b, ld) in enumerate((("veh_tank_wagon", "veh_load_oil"), ("veh_tank_wagon", "veh_load_oil"), ("veh_tank_wagon", None),
                             ("veh_cement_hopper", "veh_load_cement"), ("veh_cement_hopper", None))):
    wagon(24.5 - 0.5 * i, 34.5, b, ld)
# line 35.5: the Swift (two halves) with three coaches
diesel(27.5, 35.5, "veh_swift_half", *SWB)
diesel(27.0, 35.5, "veh_swift_half", *SWB, yaw=180)
for i in range(3):
    coach("veh_coach3", 26.5 - 0.5 * i, 35.5)
# line 36.5: the Godwit (two halves) with coal wagons
diesel(29.5, 36.5, "veh_godwit_half", *GWB)
diesel(29.0, 36.5, "veh_godwit_half", *GWB, yaw=180)
for i in range(4):
    wagon(28.5 - 0.5 * i, 36.5, "veh_wagon_empty", "veh_load_coal")
# line 37.5: the second age's Lapwing with its coaches
lapwing(20.5, 37.5)
for i in range(3):
    coach("veh_coach", 19.5 - 0.5 * i, 37.5)
# the oil well between a coal pit and a clay pit (2 x 2 each) at y 40
OW2, PIT, CLAY = (14.0, 40.0), (17.0, 40.0), (20.0, 40.0)
prop("wk_oilwell", *OW2)
prop("wk_oilwell_oil_3", *OW2)
for (bx, by), p in (((-5.5, 7.0), 9), ((-5.5, -7.5), -6)):
    x, y = at(*OW2, (bx, by))
    prop("wk_oilwell_beam", x, y, 0, 702, 0, p)
prop("wk_pit", *PIT)
prop("wk_pit_coal_3", *PIT)
x, y = at(*PIT, (-2.0, -3.0))
prop("wk_pit_wheel", x, y, 0, 1120)
prop("wk_claypit", *CLAY)
prop("wk_claypit_clay_3", *CLAY)
# a street of the third age at y 40.5 .. 41.5, fronts to -Y (towards the line)
for i, h in enumerate(("house_semi3_a", "house_flats3_a", "house_shop3_a", "house_semi3_b", "house_flats3_b", "house_row3_a", "house_flats3_a")):
    prop(h, 22.5 + i, 41.5, -90, 0)
# colour lights of each kind on line 37.5, alternately facing each way, a semaphore among them; cars and the bus at y 38.6
for i, n in enumerate(("block", "entry", "exit", "combo", "path", "path_oneway")):
    x = 21.5 + i * 1.3
    yaw = 0 if i % 2 == 0 else 180
    prop(f"sig_light_{n}", x, 37.5, yaw, 0)
    prop(("sig_light_lamp_red", "sig_light_lamp_green", "sig_light_lamp_yellow")[i % 3], x, 37.5, yaw, 0)
x = 29.5
prop("sg_block_post", x, 37.5, 0, 0)
prop("sg_block_arm", x - 0.26 / T, 37.5 - 2.60 / T, 0, 560)
prop("sg_lamp_red", x, 37.5, 0, 0)
for i, (n, yaw) in enumerate((("car_1955_a", 0), ("car_1955_d", 180), ("bus_1955", 0), ("car_1955_b", 0), ("van_1955", 180), ("car_1955_c", 0))):
    prop(n, 22.6 + i * 1.2, 38.6 + (0.3 if yaw == 180 else 0.0), yaw, 0)
shots = [("engines_40", 23.0, 36.5, -45, 40), ("engines_12", 24.5, 36.0, -30, 12), ("engines_12_b", 24.5, 36.0, -60, 12),
         ("engines_steep_12", 24.5, 36.0, -90, 12), ("engines_8", 25.5, 35.8, -30, 8), ("oilwell_40", 17.0, 39.5, -45, 40), ("oilwell_12", 16.5, 40.0, -30, 12),
         ("oilwell_steep_12", 16.5, 40.0, -90, 12), ("town_12", 25.5, 40.5, -30, 12), ("town_steep_12", 25.5, 40.5, -90, 12),
         ("signals_12", 25.0, 38.0, -30, 12), ("signals_12_b", 25.0, 38.0, -150, 12), ("all_40", 21.0, 38.0, -30, 40)]
