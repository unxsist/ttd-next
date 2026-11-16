# Every key of the game, in every mode and tool

Agreed with `build-lead` (the world's tools read no letter keys while the interface is on).

**Rule: no key does two things, anywhere.** The camera's keys work whatever tool is in hand. A tool's keys are letters
that nothing else uses, shown on the strip above the build bar next to what they change. Every key can be changed in
Settings, Controls; giving a key to an action takes it from whoever had it, who gets the old key in exchange.

| Key | What | When |
|---|---|---|
| W A S D, arrows | pan | always |
| Q, E | turn the view | always |
| R, F | tilt the view | always |
| Z, X, wheel | zoom | always (Shift+wheel while dragging a line: the end's height) |
| right drag | turn and tilt the view | always, also with a tool in hand |
| middle drag | pan | always |
| right click (no movement) | drop the drag; again: put the tool away | with a tool |
| G | go to the selection or the drag in hand | always |
| Home | the default view | always |
| Space | pause and go on | always |
| + / - | faster / slower | always |
| F5 / F9 | quick save / quick load | always |
| F8 / Shift+F8 | note (screenshot, boxes, notes, debug data, the game saved) / quick shot without a note | always |
| Y U I O | rail, road, water, air | always |
| 1 to 8 | the mode's tools in bar order | always |
| 9 / 0 | land / remove | always |
| Esc | the smallest thing first: a menu, a popover, the drag, the tool, a window; then the pause menu | always |
| Ctrl+Z | undo the newest building | always |
| V | buy (the depot of the mode in hand) | always |
| L | lines | always |
| B | finances | always |
| N | demand map | always |
| H | names in the world on or off | always |
| J | see-through buildings: every building in view down to its ground floor, or back (the cutaway, `WbCutaway.cpp`) | always |
| C | follow the vehicle of the front window | always |
| P | postcard mode (no interface) | always |
| F1 | Why? mode | always |
| F3 / F4 / F6 / F7 | interface smaller / larger, dark or light, blur | always |
| **T** | turn a station, depot, stop, quay, shipyard or airport; the shape of track (straight first, slant first, find a way) or road | a tool in hand |
| **K** | track: follow the land, keep level, no bridges or tunnels | track |
| **Shift+K** | track: the steepest gradient (1 in 8, 16, 32) | track |
| **M** | track: single or double | track |
| **Shift+M** | track: signals with the drag (none, every 8, 4, 16) | track |
| **Tab** | the tool's next choice: street or main road, stop on the road or a bay, one-way or two-way signals, raise or lower land and its size, the upgrade's kind, the airport's size | a tool with choices |
| **PgUp / PgDn** | raise / lower the end of the drag by a metre | while dragging |
| **Enter** | take the fix the tool offers | a refused plan with a fix |

Retired: Q W E R T as a tool's options, R to turn a station or airport, F to take a fix, G for the gradient, Shift held
for a road with one corner.
