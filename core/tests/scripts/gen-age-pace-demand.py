# Generates core/tests/scripts/age-pace-demand.txt: python3 core/tests/scripts/gen-age-pace-demand.py .
# Step 3d: the pace of the first age on a demand map (docs/rules/28-demand.md, the notes of step 3d).
import pathlib, sys
root = pathlib.Path(sys.argv[1])
head = """# Step 3d: the pace of the whole first age on a demand map at normal speed (docs/rules/28-demand.md, "The pace"):
#   wb_headless --seed N --towns 1 --rivers 1 --fields 1 --camps 1 --mines 1 --works 1 --demand 1 --script core/tests/scripts/age-pace-demand.txt
# age-pace.txt's natural play (the first line, the second camp, the towns' passenger line, the coal line, the tender
# engines, the ore line, the goods engine), with three changes: nothing waits for the stock while asks wait (the ore
# line's tender engine only when 400 timber is there, else a tank engine; the goods engine once 300 iron is there,
# looked at once a minute; coal to the ore line's ironworks from any pit whenever it has none, else once ore from
# any mine to the coal line's ironworks, looked at once a minute); a
# third camp for the sawmill before any ask train and a fourth once the coal line runs (timber is what towns ask),
# another pit whenever the engines burn more coal than comes in (age-pace.txt's habit, checked once a minute), once
# Passenger service is open and no served town is a city, the biggest town without passengers linked to the nearest
# town (s3d-core-b: on a demand map the gate's "a served city" is a town a station serves, goods or people), and a
# player who serves asks: once a game minute, when a town asks for a good no train brings to it and the stock holds
# 300 timber, a line from the nearest fed works of that good to the town (while no served town is a city, the served
# towns first, a blocked or hemmed-in one last, and the biggest first;
# then the least still to come; a served town before the invitation) and a tank engine with three
# wagons. The model's lines never join, so a train is never moved to another town: a train whose town asks
# for another good shuttles on, full, until it asks its good again (tank engines burn nothing).
# `set askwatch 1` counts, once a game minute, whether there is something to decide (asksreport).
# Times are minutes after the first train starts (`mark`). Generated: edit gen-age-pace-demand.py, not this file.
expect sandbox 0
paths on
home
# ---- line 1: the home camp and the start sawmill (as age-pace.txt) ----
routebuild c Wsawmill
nameline logs1
linetrain tank log 3 full
mark
set askwatch 1
untilmade timber 1 9000
clock the first timber
untilstock timber 120 30000
clock a second engine can be paid
tick 900
routebuild c Wsawmill
nameline logs2
linetrain tank log 3 full
clock the second camp's train starts
stopat 5
untilnode 1 60000
clock Signalling opens
# ---- two minutes, then line 3: two towns linked, coaches when 120 timber is free ----
tick 3600
routebuild T1:8 T2:8
nameline towns
untilstock timber 120 30000
linetrain tank coach 3
clock the passenger train starts
# ---- a third camp for the sawmill before any ask train: timber is what towns ask ----
untilstock timber 200 30000
routebuild c Wsawmill
nameline logs3
linetrain tank log 3 full
clock a third camp starts
"""
# the asks, once a game minute: timber from the start, iron once the ironworks is fed (Iron). A player who wants
# the gate's city serves the biggest town first, and keeps a reserve to build with: no new ask train below 300
# timber. The iron line from the ironworks to the town, or the other way round on odd minutes (a full load at the
# ironworks either way).
def habit(i):
    iron = ("try routebuild Fironworks Biron:4|Biron:1" if i % 2 == 0
            else "try routebuild Biron:4|Biron:1 Fironworks")
    load = "full" if i % 2 == 0 else "full2"  # a full load at the ironworks
    return f"""ifnamed goodsok ifunnamed goodscoal ifstock iron 300 useline coal
ifnamed goodsok ifunnamed goodscoal ifstock iron 300 nameline goodscoal
ifnamed goodscoal ifunnamed goodsdone try lineswap goods coal 5 full
ifnamed goodscoal ifunnamed goodsdone nameline goodsdone
ifnamed goodsdone ifunnamed goodsclock clock the goods engine hauls the coal
ifnamed goodsdone ifunnamed goodsclock nameline goodsclock
ifnamed ore ifnocoal useline ore
ifnamed ore ifnocoal ifstock timber 200 try routebuild K Rironworks
ifnew try linetrain tank coal 3 full
ifnew clock coal to the ore line's ironworks
ifnamed ore ifunnamed ore2 ifnocoal useline coal
ifnamed ore ifunnamed ore2 ifnocoal ifstock timber 200 try routebuild M Rironworks
ifnew nameline ore2
ifnew try linetrain tank ore 3 full
ifnew clock ore to the coal line's ironworks
ifnamed passok ifnocity ifunnamed towns2 ifstock timber 200 try routebuild X:8 S:8|V:8
ifnew nameline towns2
ifnew try linetrain tank coach 3
ifnew clock a town linked for a city
ifdraining ifstock timber 200 try routebuild k a12
ifnew try linetrain tank coal 3 full
ifnew clock a pit for the engines' coal
ifnamed coal ifunnamed logs4 ifstock timber 200 try routebuild c Wsawmill
ifnew nameline logs4
ifnew try linetrain tank log 3 full
ifnew clock a fourth camp starts
ifaskfree timber ifstock timber {RESERVE} try routebuild Fsawmill Btimber:4|Btimber:1
ifnew try linetrain tank open 3 full
ifnew clock a timber train for an ask
ifaskfree iron ifstock timber {RESERVE} {iron}
ifnew try linetrain tank flat 3 {load}
ifnew clock an iron train for an ask
"""
RESERVE = 300
# the nodes' own steps (age-pace.txt's, each once, whenever its node is open)
nodes = """on 6 clock Coal opens
on 6 tick 2700
on 6 try routebuild k Wironworks|a12
on 6 nameline coal
on 6 try untilstock timber 120 30000
on 6 try linetrain tank coal 3 full
on 6 clock the coal train starts
on 6 done
on 2 clock A stronger engine opens
on 2 tick 1800
on 2 useline towns
on 2 try lineswap tender coach 5
on 2 clock the tender engine runs the passengers
on 2 done
on 9 clock Iron opens
on 9 tick 3600
on 9 useline coal
on 9 try routebuild m Rironworks|Wironworks
on 9 nameline ore
on 9 ifstock timber 400 try linetrain tender ore 5 full
on 9 iftrainless try untilstock timber 120 30000
on 9 iftrainless try linetrain tank ore 3 full
on 9 tick 1800
on 9 ifnocoal try routebuild k Rironworks
on 9 ifnocoal try untilstock timber 120 30000
on 9 ifnocoal ifroute try linetrain tank coal 3 full
on 9 clock the ore train starts
on 9 done
on 10 clock A goods engine opens
on 10 nameline goodsok
on 10 done
on 8 clock Town supplies opens
on 8 done
on 3 clock Bridges and tunnels opens
on 3 done
on 7 clock Passenger service opens
on 7 nameline passok
on 7 done
on 22 clock Founding opens
on 22 done
on 11 clock Iron bridges and big stations opens
on 11 done
"""
body = ""
for i in range(160):
    body += "tick 1800\n" + nodes + habit(i)
tail = """untilnode 5 600000
resume
clock The next age opens
nodetimes
asks
asksreport
towns
stock
works
expect idle 999
# ---- the pace on a demand map (seeds 1, 3, 36; the notes of step 3d, "The pace of the first age"): each node
# in its window, the gate within about a fifth of age-pace.txt's (64.5 to 72.3 minutes on these maps). Seed 7 is not
# run: this model boxes its one passenger city in with its own lines and finds no iron line to another town ----
expect age 2
expect nodeat 1 6 9
expect nodeat 6 21 29
expect nodeat 8 23 31
expect nodeat 3 24 35
expect nodeat 2 27 36
expect nodeat 9 28 45
expect nodeat 7 48 68
expect nodeat 10 34 62
expect nodeat 11 42 70
expect nodeat 22 43 75
expect nodeat 5 64 88
"""
(root / "core/tests/scripts/age-pace-demand.txt").write_text(head + body + tail)
