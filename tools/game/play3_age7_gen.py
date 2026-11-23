#!/usr/bin/env python3
"""Playtest 2b, session 7 (the morning's numbers: fuel by time, the amounts after Coal cut): writes
tools/game/scripts/play3_age7.txt. Session 2's play (play3_age_gen.py) with: every timestamp also says which nodes are
open; the ironworks before the long bridge and the tunnel (a player builds what the new node brings first); a save when
the tender engine starts, loaded after the gate for the crawl on the new fuel (the coal train stopped at 150 to 300 coal).
Originally: writes tools/game/scripts/play3_age.txt, the first age to its gate on the player's New map
of seed 1, through the game's own input (the notes of step 2b-playtest). The places are those of smoke_age.txt (found on
this map by core/tests/scripts/age-first.txt); everything else goes through the bar, the cards and the map as a hand
would: trains are bought in the depot's card, orders given by Add stop and clicks on the platforms, trains stopped by
their card. The clock runs fast between steps (`warp`), at Normal for every still.
    python3 tools/game/play3_age7_gen.py > tools/game/scripts/play3_age7.txt
"""
L = []
shots = [0]


def w(*lines):
    L.extend(lines)


def shot(name, wait=24):
    shots[0] += 1
    w(f"wait {wait}", f"jshot p7_{shots[0]:02d}_{name}")


def safe():
    # a blind Esc with nothing open brings up the menu (as TTD's): said by the check, then put right so the run goes on
    w("expect screen none", "screen none", "wait 4")


def tick(what):
    # the game's time and the stock, written to expect.txt (the found values are what matters)
    w(f"log == {what}", "expect tick", "expect stock timber >= 0", "expect stock coal >= 0", "expect stock iron >= 0")
    # which nodes are open now (core ids: 1 Signalling, 6 Coal, 2 engine, 8 supplies, 3 bridges, 9 Iron, 7 passengers,
    # 10 goods engine, 11 iron bridges, 5 the gate): "reached" or not
    for k in (1, 6, 2, 8, 3, 9, 7, 10, 11, 5):
        w(f"until nodeid {k} 0 0.02")


def click(ui, wait=8):
    w(f"xmouse ui:{ui}", "wait 3", "xclick", f"wait {wait}")


def fast(until, warp=400):
    w("speed 1", f"warp {warp}", until, "warp 1")


def buy(depot_tile, cam, kinds, stops, full=True, name=None, shots_on=False):
    """A train through the depot's card: the depot clicked on the map, New vehicle, a click per vehicle, Orders,
    Add stop, a click on each station's platform, the full-load flag, Start."""
    w(f"cam {cam}", "wait 10", f"xmouse tile:{depot_tile}", "wait 6", "xclick", "wait 12", "expect panel depot")
    click("depot_new", 12)
    if shots_on:
        shot(f"{name}_buy_tiles")
    for k in kinds:
        w(f"xmouse ui:buy_{k}", "wait 4", "xclick", "wait 5")
    if shots_on:
        w(f"xmouse ui:buy_{kinds[-1]}", "wait 40")
        shot(f"{name}_bought")
    click("depot_open", 12)
    w("expect panel train")
    click("order_add", 6)
    for (c, t) in stops:
        w(f"cam {c}", "wait 10", f"xmouse tile:{t}", "wait 8", "xclick", "wait 8")
    if full:
        click("order_full_load_0", 6)
    if shots_on:
        shot(f"{name}_orders")
    click("train_go", 8)
    w("xkey Escape", "xkey Escape", "wait 6", "expect screen none")


def train_card(train):
    """A train's card from the bar's train list."""
    click("trains", 14)
    # (the card's live window comes a moment after the card and moves its controls: finding 3; wait for it)
    click(f"open_train_{train}", 50)
    w(f"expect panel train {train}")


w("# Playtest 2b, session 2: the first age to its gate (made by tools/game/play3_age_gen.py; do not edit by hand).",
  "#   UE_RUN_TIMEOUT_S=3000 UE_GAME_DIR=C:/Games/Waybill-playtest tools/game/run.sh pt3-age tools/game/scripts/play3_age.txt --res 3440x1440 --packaged",
  "preset 3", "world camps 1", "world mines 1", "play", "speed 1", "newmap_player 1", "waitsec 8",
  "expect age on", "expect sources pit >= 4 asleep", "expect sources mine >= 3 asleep", "expect towns_min 3",
  "expect guide serve_camp", "bail")
shot("first_view")
click("research_open", 40)
shot("tree_start", 20)
w("xkey Escape", "wait 8")
safe()

# ---- the log line by the camp at 66 91 ----
w("cam 74 88 -40 50", "wait 10")
click("tool_station")
w("xdrag tile:61.5,88.5 tile:64.5,88.5 16", "wait 10", "expect exec_ok")
click("tool_works", 10)
click("works_kind_0", 6)
w("xmouse tile:83.5,89.5", "wait 10", "expect preview_ok", "xclick", "wait 20", "expect exec_ok", "expect works 1")
click("tool_station")
w("xdrag tile:83.5,88.5 tile:86.5,88.5 16", "wait 10", "expect exec_ok", "expect stations 2")
click("tool_track")
w("xdrag tile:65.5,88.5 tile:82.5,88.5 30", "wait 10", "expect exec_ok")
click("tool_depot")
w("xmouse tile:67.5,89.2", "wait 6", "xclick", "wait 12", "expect depots 1", "xkey Escape", "wait 6")
buy("67.5,89.2", "74 88 -40 50", [0, 5, 5, 5], [("74 88 -40 50", "62.5,88.5"), ("74 88 -40 50", "84.5,88.5")], name="t1")
w("expect trains 1", "expect orders 1 2", "expect fullload 1 0 1")
tick("train 1 started (the model's minute 0)")
fast("until stock 1 10 300", 60)
tick("first timber")
w("speed 1", "cam 84 89 -35 22")
shot("first_timber")


# ---- two towns linked: stations 3 and 4, depot 2; coaches and two open wagons when 120 timber is free ----
w("speed 0", "cam 96 89 -40 56", "wait 10")
click("tool_station")
w("xmouse tile:82.5,92.5", "xpress", "xmouse tile:85.5,92.5", "wait 12")
shot("town_station_ghost")
w("xrelease", "wait 10", "expect exec_ok")
click("tool_track")
w("xdrag tile:86.5,92.5 tile:107.5,92.5 30", "wait 8", "expect exec_ok",
  "xmouse tile:108.25,92.25", "wait 4", "xclick", "wait 8", "expect exec_ok",
  "xdrag tile:108.5,91.5 tile:108.5,86.5 24", "wait 8", "expect exec_ok")
click("tool_station")
w("xkey Z", "wait 4", "xdrag tile:108.5,82.5 tile:108.5,85.5 16", "wait 10", "expect exec_ok", "xkey Z", "expect stations 4")
click("tool_depot")
w("xmouse tile:87.5,93.2", "wait 6", "xclick", "wait 12", "expect depots 2", "xkey Escape", "wait 6")
shot("town_line_built")
tick("town line built; waiting for 120 timber")
fast("until stock 1 120 600", 60)
tick("120 timber for the passenger engine")
w("speed 1")
buy("87.5,93.2", "96 89 -40 56", [0, 2, 2, 2, 1, 1], [("96 89 -40 56", "83.5,92.5"), ("96 89 -40 56", "108.5,83.5")],
    full=False, name="t2", shots_on=True)
w("expect trains 2", "expect orders 2 2")
fast("until carried 0 30 600", 60)
tick("first 30 passengers carried")
w("speed 1", "chain cam train:2 -35 14")
shot("passenger_train")


# ---- the second camp (83 79) to the same sawmill: stations 5 and 6, depot 3, train 3 ----
w("speed 0", "cam 82 80 -40 36", "wait 10")
click("tool_station")
w("xdrag tile:82.5,76.5 tile:85.5,76.5 16", "wait 8", "expect exec_ok")
click("tool_track")
w("xdrag tile:81.5,76.5 tile:80.5,76.5 12", "wait 8", "expect exec_ok",
  "xmouse tile:79.75,76.75", "wait 4", "xclick", "wait 8", "expect exec_ok",
  "xdrag tile:79.5,77.5 tile:79.5,82.5 20", "wait 8", "expect exec_ok")
click("tool_station")
w("xkey Z", "wait 4", "xdrag tile:79.5,83.5 tile:79.5,86.5 16", "wait 10", "expect exec_ok", "xkey Z", "expect stations 6")
click("tool_depot")
w("xmouse tile:80.5,77.2", "wait 6", "xclick", "wait 12", "expect depots 3", "xkey Escape", "wait 6")
tick("second camp's line built; waiting for 120 timber")
fast("until stock 1 120 600", 60)
tick("120 timber for the second log engine")
w("speed 1")
buy("80.5,77.2", "82 80 -40 36", [0, 5, 5, 5], [("82 80 -40 36", "83.5,76.5"), ("82 80 -40 36", "79.5,84.5")], name="t3")
w("expect trains 3", "expect orders 3 2")

# ---- Signalling, then Coal ----
fast("until nodeid 1 0 900", 100)
tick("SIGNALLING open (model 7.1)")
w("speed 1")
shot("signalling_open", 40)

fast("until nodeid 6 0 1200", 100)
tick("COAL open (model 18.9)")
w("speed 1", "wait 10")
shot("coal_open_event", 6)
shot("coal_open_later", 60)
w("expect sources pit >= 4 awake", "expect strip coal open", "expect vehicle 6 open", "expect news woke")
w("xmouse ui:news_top", "wait 40")
shot("coal_news_hover", 4)
w("xclick", "wait 40")
shot("coal_news_clicked", 10)
safe()
w("chain cam pit:1 -40 14")
shot("pit_awake", 40)

# ---- the coal line from the pit at 119 105: stations 7 and 8, depot 4, train 4 with coal wagons ----
w("speed 0", "cam 118 100 -40 30", "wait 10")
click("tool_station")
w("xmouse tile:114.5,102.5", "xpress", "xmouse tile:117.5,102.5", "wait 12")
shot("pit_station_ghost")
w("xrelease", "wait 10", "expect exec_ok")
click("tool_track")
w("xdrag tile:118.5,102.5 tile:119.5,102.5 12", "wait 8", "expect exec_ok",
  "xmouse tile:120.25,102.25", "wait 4", "xclick", "wait 8", "expect exec_ok",
  "xdrag tile:120.5,101.5 tile:120.5,99.5 16", "wait 8", "expect exec_ok")
click("tool_station")
w("xkey Z", "wait 4", "xdrag tile:120.5,95.5 tile:120.5,98.5 16", "wait 10", "expect exec_ok", "xkey Z", "expect stations 8")
click("tool_depot")
w("xmouse tile:119.5,103.2", "wait 6", "xclick", "wait 12", "expect depots 4", "xkey Escape", "wait 6")
tick("coal line built; waiting for 120 timber")
fast("until stock 1 120 600", 60)
w("speed 1")
buy("119.5,103.2", "118 100 -40 30", [0, 6, 6, 6], [("118 100 -40 30", "115.5,102.5"), ("118 100 -40 30", "120.5,96.5")],
    name="t4", shots_on=True)
w("expect trains 4", "expect orders 4 2")
tick("coal train started")
fast("until stock 2 60 600", 60)
tick("first 60 coal in the strip")
w("speed 1", "cam 118 100 -40 24")
shot("coal_in_strip")
w("xmouse ui:stock_2", "wait 40")
shot("coal_chip_hover", 4)
w("xmouse 1720 600")

# ---- A stronger engine: a tender engine (600 timber) on a third camp's line; it burns the coal ----
fast("until nodeid 2 0 1800", 100)
tick("A STRONGER ENGINE open (model 24.9)")
w("speed 1", "wait 30", "expect vehicle 3 open", "expect vehicle 3 burns")
shot("engine_open")
w("speed 0", "chain plan 3", "expect plan 3", "chain cam plan:3mid -35 30", "wait 10")
click("tool_station")
w("xdrag plan:3a0 plan:3a1 20", "wait 8", "expect exec_ok", "xdrag plan:3b0 plan:3b1 20", "wait 8", "expect exec_ok", "expect stations 10")
click("tool_works", 10)
click("works_kind_0", 6)
w("xmouse plan:3works", "wait 10", "expect preview_ok", "xclick", "wait 20", "expect exec_ok", "expect works 2")
click("tool_track")
w("xdrag plan:3line0 plan:3line1 30", "wait 8", "expect exec_ok")
click("tool_depot")
w("xmouse plan:3depot", "wait 6", "xclick", "wait 12", "expect depots 5", "xkey Escape", "wait 6")
tick("third camp's line built; saving for the tender engine (600 timber)")
fast("until stock 1 600 1800", 100)
tick("600 timber for the tender engine")
w("speed 1", "chain cam plan:3depot -40 24", "wait 10", "xmouse plan:3depot", "wait 6", "xclick", "wait 12", "expect panel depot")
click("depot_new", 12)
w("xmouse ui:buy_3", "wait 40")
shot("tender_engine_tile", 4)
w("xclick", "wait 6")
for k in (5, 5, 5):
    w(f"xmouse ui:buy_{k}", "wait 4", "xclick", "wait 5")
click("depot_open", 12)
w("expect panel train")
click("order_add", 6)
w("chain cam plan:3mid -35 30", "wait 10", "xmouse plan:3a0+1,0", "wait 8", "xclick", "wait 8", "xmouse plan:3b0+1,0", "wait 8", "xclick", "wait 8")
click("order_full_load_0", 6)
shot("tender_train_card")
click("train_go", 8)
w("xkey Escape", "xkey Escape", "wait 6", "expect trains 5", "expect burns 5 1", "expect burns 1 0")
tick("tender engine started")
fast("waitsec 4", 30)
w("speed 1", "chain cam train:5 -35 12")
shot("tender_engine_running")
train_card(5)
shot("tender_card_fuel", 40)
w("xkey Escape", "xkey Escape", "wait 6")
safe()

# ---- a save here: the crawl is played from it after the gate ----
w("savegame slot 2", "wait 30", "expect save slot_2 used")

# ---- the town's card; Town supplies; a building site and a house ----
w("chain cam townof:4 -40 26", "wait 20")
shot("town_before")
w("chain cam townof:4 -40 26", "wait 10", "xmouse ui:open_town_3", "wait 8", "xclick", "wait 20", "expect panel town")
shot("town_card", 40)
w("xkey Escape", "wait 6")
safe()
fast("until nodeid 8 0 2400", 150)
tick("TOWN SUPPLIES open (model 29.9)")
w("speed 1", "wait 40")
shot("town_supplies_open")
fast("until sites 0 1 1800", 150)
w("speed 1", "chain cam bsite:0 -40 12")
shot("building_site", 30)

# ---- Bridges and tunnels: a long bridge and a tunnel paid for ----
fast("until nodeid 3 0 3000", 200)
tick("BRIDGES AND TUNNELS open (model 31.1)")
w("speed 1", "wait 40")
shot("bridges_open")
# ---- Passenger service and Iron ----
fast("until nodeid 9 0 3600", 300)
tick("IRON open (model 39.9)")
w("speed 1", "wait 40", "expect sources mine >= 3 awake", "expect unlocked works_kind_1", "expect vehicle 7 open")
shot("iron_open")
w("chain cam mine:2 -40 14")
shot("mine_awake", 40)
w("cam 122 96 -40 26", "wait 10")
click("tool_works", 12)
w("xmouse ui:works_kind_1", "wait 40")
shot("works_tray_ironworks", 4)
w("xclick", "wait 6", "xmouse tile:123.5,95.5", "wait 12")
shot("ironworks_ghost")
tick("at the ironworks' ghost (400 timber)")
fast("until stock 1 400 1800", 100)
w("speed 1", "xmouse tile:123.6,95.5", "wait 12", "expect preview_ok", "xclick", "wait 40", "expect exec_ok", "expect works 3")
shot("ironworks_placed")
w("xkey Escape", "wait 6", "xmouse tile:124.5,95.5", "wait 8", "xclick", "wait 20", "expect panel works")
shot("ironworks_card_lacks_both", 40)
w("xkey Escape", "wait 6")
safe()
# the ore line from the mine at 104 62: stations 11 and 12, depot 6, train 6
w("speed 0", "cam 110 62 -40 40", "wait 10")
click("tool_station")
w("xdrag tile:99.5,59.5 tile:102.5,59.5 16", "wait 8", "expect exec_ok")
click("tool_track")
w("xdrag tile:103.5,59.5 tile:118.5,59.5 30", "wait 8", "expect exec_ok",
  "xmouse tile:119.25,59.75", "wait 4", "xclick", "wait 8", "expect exec_ok",
  "cam 116 74 -40 70", "wait 10", "xdrag tile:119.5,60.5 tile:119.5,87.5 40", "wait 8", "expect exec_ok", "cam 119 90 -40 26", "wait 10")
click("tool_station")
w("xkey Z", "wait 4", "xdrag tile:119.5,88.5 tile:119.5,91.5 16", "wait 10", "expect exec_ok", "xkey Z", "expect stations 12",
  "cam 104 60 -40 20", "wait 10")
click("tool_depot")
w("xmouse tile:104.5,60.2", "wait 6", "xclick", "wait 12", "expect depots 6", "xkey Escape", "wait 6")
fast("until stock 1 120 900", 100)
w("speed 1")
buy("104.5,60.2", "104 60 -40 20", [0, 7, 7, 7], [("104 60 -40 20", "100.5,59.5"), ("119 90 -40 26", "119.5,89.5")],
    name="t6", shots_on=True)
w("expect trains 6", "expect orders 6 2")
tick("ore train started")
# the ironworks has coal (the coal train sets it down beside it) and no ore yet: the card says which
w("cam 122 96 -40 22", "wait 10", "xmouse tile:124.5,95.5", "wait 8", "xclick", "wait 20")
shot("ironworks_card_lacks_ore", 40)
w("xkey Escape", "wait 6")
safe()
fast("until stock 4 1 1800", 100)
tick("first iron")
w("speed 1", "cam 122 96 -40 22", "expect strip iron open", "expect working 2 1")
shot("ironworks_working", 60)
w("xmouse tile:124.5,95.5", "wait 8", "xclick", "wait 20")
shot("ironworks_card_working", 60)
w("xkey Escape", "wait 6")
safe()
# starved of ore on purpose
train_card(6)
click("train_go", 8)
w("xkey Escape", "xkey Escape", "wait 6")
safe()
fast("until lacks 2 1 1800", 100)
w("speed 1", "cam 122 96 -40 22", "expect lacks 2 iron_ore", "expect working 2 0")
shot("ironworks_starved_mark", 40)
w("xmouse tile:124.5,95.5", "wait 8", "xclick", "wait 20")
shot("ironworks_card_starved", 40)
w("xkey Escape", "wait 6")
safe()
train_card(6)
click("train_go", 8)
w("xkey Escape", "xkey Escape", "wait 6")
safe()

# ---- the long bridge and the tunnel, when the timber is there ----
tick("saving for the long bridge (500 timber)")
fast("until stock 1 500 1800", 200)
tick("500 timber for the long bridge")
w("speed 0", "chain plan 4", "expect plan 4", "chain cam plan:4bridge0 -35 26", "wait 10")
click("tool_bridge")
w("xmouse plan:4bridge0", "xpress", "xmouse plan:4bridge0+6,0", "wait 12")
shot("long_bridge_ghost")
w("xrelease", "wait 30", "expect exec_ok", "expect bridges 1")
shot("long_bridge_built")
w("xkey Escape")
tick("long bridge paid; saving for the tunnel")
fast("until stock 1 480 1800", 200)
tick("480 timber for the tunnel")
w("speed 0", "cam 71 31 -45 20", "wait 20")
click("tool_tunnel")
w("xmouse tile:70.5,31.5", "wait 12", "expect preview_ok")
shot("tunnel_ghost")
w("xclick", "wait 30", "expect exec_ok", "expect tunnels 1")
shot("tunnel_built")
w("xkey Escape", "wait 6")
safe()
tick("bridge and tunnel paid")


# ---- the last nodes: Passenger service, a goods engine, iron bridges, the gate ----
fast("until nodeid 7 0 3600", 400)
tick("PASSENGER SERVICE open (model 56.4)")
fast("until nodeid 10 0 3600", 400)
tick("A GOODS ENGINE open (model 79.6)")
w("speed 1", "wait 40")
shot("goods_engine_open")
fast("until stock 4 300 2400", 200)
tick("300 iron for the goods engine")
# the coal train becomes a goods engine with eight coal wagons (the old one sold: one train on a one-platform line)
train_card(4)
click("train_depot", 8)
w("xkey Escape", "xkey Escape", "wait 6")
safe()
fast("until status 4 train_in_depot 300", 60)
w("speed 1", "cam 118 100 -40 30", "wait 10", "xmouse tile:119.5,103.2", "wait 6", "xclick", "wait 12", "expect panel depot")
shot("coal_train_in_depot")
click("depot_sell", 12)
shot("coal_train_sold")
w("expect trains 5")
click("depot_new", 12)
w("xmouse ui:buy_9", "wait 40")
shot("goods_engine_tile", 4)
w("xclick", "wait 6")
for k in (6, 6, 6, 6, 6, 6, 6, 6):
    w(f"xmouse ui:buy_{k}", "wait 4", "xclick", "wait 5")
shot("goods_train_bought")
click("depot_open", 12)
click("order_add", 6)
w("xmouse tile:115.5,102.5", "wait 8", "xclick", "wait 8", "xmouse tile:120.5,96.5", "wait 8", "xclick", "wait 8")
click("order_full_load_0", 6)
click("train_go", 8)
w("xkey Escape", "xkey Escape", "wait 6", "expect trains 6")
tick("goods engine coal train started")
fast("waitsec 6", 30)
w("speed 1", "cam 118 100 -40 30")
shot("goods_engine_running", 40)

fast("until nodeid 11 0 3600", 400)
tick("IRON BRIDGES AND BIG STATIONS open (model 86.0)")
w("speed 1", "wait 40")
shot("grand_open")
click("research_open", 30)
shot("tree_before_gate", 30)
w("xkey Escape", "wait 6")
safe()
# a save from before the gate (session 6 loads it after the gate)
w("savegame slot 3", "wait 30", "expect save slot_3 used")
w("chain cam townof:4 -40 40")
w("speed 1", "warp 400", "until age 0 1 3600", "warp 1")
tick("THE GATE open (model 96.8)")
w("speed 1", "waitsec 0.5")
shot("gate_event_0s", 2)
w("waitsec 0.7")
shot("gate_event_1s", 2)
w("waitsec 1.5")
shot("gate_event_3s", 2)
w("waitsec 4")
shot("gate_event_7s", 2)
w("expect age done", "expect news age", "expect world_event gate")
w("waitsec 6")
shot("gate_event_13s", 2)
w("xmouse ui:news_top", "wait 40")
shot("gate_news_hover", 4)
w("xmouse 1720 600", "waitsec 10")
shot("after_gate", 30)
click("research_open", 30)
shot("tree_after_gate", 30)
w("xkey Escape", "wait 6")
safe()
fast("waitsec 4", 60)
w("speed 1")
shot("playing_on_after_gate", 30)
COAL = 4     # the coal train
# ---- the crawl on the new fuel: the save at the tender engine's start; the coal train stopped at 150 to 300 coal ----
w("loadgame slot 2", "wait 60", "expect age open", "expect trains 5")
tick("slot 2 loaded (the tender engine just started)")
fast("until stock 2 150 900", 30)
tick("150 coal or more: the coal train is stopped now")
train_card(COAL)
shot("coal_train_card")
click("train_go", 8)
w(f"expect status {COAL} train_stopped")
shot("coal_train_stopped")
w("xkey Escape", "xkey Escape", "wait 6")
safe()
tick("coal train stopped on purpose")
# the warning comes before the crawl: looked for every game minute and a half (the found value says when)
for i in range(30):
    w("speed 1", "warp 60", "waitsec 1", "warp 1", f"log == low-coal probe {i}", "expect tick", "expect stock coal >= 0", "expect strip coal low", "expect crawling >= 1")
    if i in (5, 15, 25):
        shot(f"coal_running_down_{i}", 6)
w("speed 1", "chain cam train:5 -35 30")
shot("coal_low_warning", 40)
w("xmouse ui:stock_2", "wait 40")
shot("coal_low_hover", 4)
w("xmouse 1720 600", "expect strip coal low")
fast("until crawl 5 1 900", 60)
tick("the tender engine crawls")
w("speed 1", "chain cam train:5 -35 14", "expect crawl 5 1", "expect crawling >= 1", "expect news crawl")
shot("crawl_close", 40)
w("chain cam train:5 -35 40")
shot("crawl_wide", 30)
w("xmouse ui:news_top", "wait 40")
shot("crawl_news_hover", 4)
w("xclick", "wait 40")
shot("crawl_news_clicked", 10)
safe()
train_card(5)
shot("crawl_train_card", 40)
w("xkey Escape", "xkey Escape", "wait 6")
safe()
train_card(COAL)
shot("cure_coal_train_card", 20)
click("train_go", 8)
w(f"expect status {COAL} train_stopped")     # a probe: the found status says what the click did
shot("cure_after_start", 20)
w("xkey Escape", "xkey Escape", "wait 6")
safe()
tick("coal train started again (the cure)")
fast("until stock 2 1 120", 60)
tick("coal in the stock again")
fast("until crawl 5 0 240", 60)
tick("the tender engine runs freely again")
w("speed 1", "expect crawl 5 0")
shot("crawl_cured", 40)


w("expect goods_event boarded passengers", "expect goods_event alighted passengers", "expect goods_event made timber",
  "expect goods_event loaded coal", "expect goods_event burned coal", "expect goods_event made iron",
  "expect stand_ins_max 0", "expect default_materials_max 0", "quit")
print("\n".join(L))
