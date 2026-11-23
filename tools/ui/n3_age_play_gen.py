# makes tools/game/scripts/n3_age_play.txt: game-age's smoke_age.txt with ui-age's shots of the cards at each stage
src=open('tools/game/scripts/smoke_age.txt').read().split('\n')
ins={
 'jshot n3_game_mine_dormant': '''# ui-age: a pit asleep: its chip with the padlock (the node on hover), its card; the tree at the start
chain cam site:8 -40 16
wait 30
xmouse ui:open_works_8
wait 40
jshot n3a_chip_pit_asleep
xclick
wait 10
jshot n3a_card_pit_asleep
close
xmouse 4 720
action research_open
waitsec 1
jshot n3a_tree_start
action research_close''',
 'jshot n3_game_passengers': '''# ui-age: the towns' cards and chips with passengers moving
action go_town_1
action open_town_1
waitsec 2
jshot n3a_card_town_1
action go_town_2
action open_town_2
waitsec 2
jshot n3a_card_town_2
action go_town_3
action open_town_3
waitsec 2
jshot n3a_card_town_3
close
xmouse 4 720
cam 96 89 -40 56
waitsec 1
jshot n3a_map_towns
open station 3
waitsec 1
jshot n3a_card_station_people
close''',
 'jshot n3_game_pit_awake': '''# ui-age: the pit awake with no station: its chip's mark and its card; the tree with two nodes open
xmouse ui:open_works_8
wait 6
xclick
wait 10
jshot n3a_card_pit_awake
close
xmouse 4 720
action research_open
waitsec 1
jshot n3a_tree_coal
action research_close''',
 'jshot n3_game_coal_loading': '''# ui-age: the coal train's card, the pit's card while it is served
open train 4
waitsec 1
jshot n3a_card_train_coal
close
chain cam site:8 -40 16
wait 20
xmouse ui:open_works_8
wait 6
xclick
wait 10
jshot n3a_card_pit_served
close
xmouse 4 720''',
 'jshot n3_game_tender_running': '''# ui-age: an engine that burns coal: its card, and the depot's buy tray
open train 5
waitsec 1
jshot n3a_card_train_burns
open depot 5
action depot_new
waitsec 1
jshot n3a_depot_buy
xmouse ui:buy_3
wait 40
jshot n3a_depot_buy_hover
close
xmouse 4 720''',
 'jshot n3_game_crawl': '''# ui-age: out of coal: the mark on the card, the tag, the list and over the map
open train 5
waitsec 1
jshot n3a_card_train_crawl
open trains 0
waitsec 1
jshot n3a_list_crawl
close
chain cam train:5 -35 24
waitsec 1
jshot n3a_map_crawl''',
 'expect save auto_1 used': '''# ui-age: the screen of saves: to load, to save by hand, the one question
action saves_load
waitsec 1
jshot n3a_saves_load
action saves_close
action saves_save
waitsec 1
xmouse ui:saves_pick_3
wait 10
jshot n3a_saves_save
action saves_ask_delete_3
wait 10
jshot n3a_saves_ask
action saves_no
action saves_close
# the quiet mark when Ctrl+S saves
savegame quick
wait 20
jshot n3a_save_mark
waitsec 1
jshot n3a_save_mark_done''',
 'jshot n3_game_mine_awake': '''# ui-age: the tree in the middle of the age
action research_open
waitsec 1
jshot n3a_tree_mid
action research_close''',
 'jshot n3_game_ironworks_working': '''# ui-age: the ironworks' card while it works (two inputs, iron out)
xmouse works:1
wait 4
xclick
wait 12
jshot n3a_card_ironworks_working
close
xmouse 4 720''',
 'jshot n3_game_ironworks_starved': '''# ui-age: the ironworks short of one input: the mark on its chip, its card
xmouse 4 720
chain cam works:1 -40 30
wait 20
jshot n3a_map_ironworks_lacks
xmouse works:1
wait 4
xclick
wait 12
jshot n3a_card_ironworks_lacks
close
xmouse 4 720''',
 'jshot n3_game_town_city': '''# ui-age: the age done: the tree with its door open, the city's card, the screen of saves late in the age
action research_open
waitsec 1
jshot n3a_tree_done
action research_close
action open_town_3
waitsec 2
jshot n3a_card_town_city
close
savegame slot 1
savegame slot 2
until pictures 0 1 10
action saves_load
waitsec 1
jshot n3a_saves_late
action saves_close
# the quiet mark when the game saves itself
savegame auto
wait 20
jshot n3a_save_mark_auto
# from the title (the Esc menu in play): the Load row opens the same screen over the title
screen menu
waitsec 1
jshot n3a_title
action menu_load
waitsec 1
jshot n3a_title_load
action saves_close
screen none
# Dutch: the tree
lang nl
action research_open
waitsec 1
jshot n3a_tree_nl
action research_close
lang en''',
 'expect world_event house': '''# ui-age: a town that grows: its card; the tree as far as this slice plays
action go_town_1
action open_town_1
waitsec 2
jshot n3a_card_town_grown
close
action research_open
waitsec 1
jshot n3a_tree_late
action research_close''',
}
out=[]
used=set()
seen_first_bail=False
for l in src:
    k=l.strip()
    # a capture goes on past one failed check of the smoke (the first bail, after the map's own checks, stays)
    if k=='bail':
        if seen_first_bail: continue
        seen_first_bail=True
    out.append(l)
    if k in ins and k not in used:
        used.add(k); out.extend(ins[k].split('\n'))
missing=set(ins)-used
assert not missing, missing
head='''# step 2b ui-age: the age's cards and screens at each stage of play. This is game-age's smoke_age.txt with ui-age's shots
# put in (made by the helper's generator; when smoke_age.txt changes, make it again). Shots: n3a_*.
#   tools/game/run.sh n3-age-play tools/game/scripts/n3_age_play.txt --res 3440x1440
'''
open('tools/game/scripts/n3_age_play.txt','w').write(head+'\n'.join(out))
print(len(out))
