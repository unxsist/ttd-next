# The era trains: dimensions from the sidecars

Metres; y along the vehicle from its origin (the middle of the length over couplers), nose at -y; z = 0 the rail top (maglev: the running surface). Generated from `art/export/rolling/*.json` (2026-11-14).

| Vehicle | Class | Era | Length | Axles: y (radius) | Bogie pivots: y | Rigid span | Width | Top above rail | Tris body / all parts |
|---|---|---|---|---|---|---|---|---|---|
| `loco_stream_1937_a` | Hobby | 1937 | 13.40 | -5.21 (r 0.485, bogie), -3.08 (r 0.485, bogie), -1.60 (r 1.015), +0.53 (r 1.015), +2.66 (r 1.015), +5.00 (r 0.560, bogie) | -4.15, +5.00 | 9.15 | 2.84 | 4.04 | 45,153 / 122,293 |
| `tender_stream_1937_a` | Hobby | 1937 | 8.60 | -3.45 (r 0.525, bogie), -1.05 (r 0.525, bogie), +1.05 (r 0.525, bogie), +3.45 (r 0.525, bogie) | -2.25, +2.25 | 4.50 | 2.80 | 4.01 | 26,784 / 71,776 |
| `coach_1935_a` | Deco steel open coach | 1935 | 20.00 | -7.45 (r 0.525, bogie), -5.05 (r 0.525, bogie), +5.05 (r 0.525, bogie), +7.45 (r 0.525, bogie) | -6.25, +6.25 | 12.50 | 3.00 | 4.01 | 57,642 / 102,634 |
| `loco_diesel_1960_a` | Raven | 1960 | 20.00 | -8.13 (r 0.550, bogie), -6.15 (r 0.550, bogie), -4.17 (r 0.550, bogie), +4.17 (r 0.550, bogie), +6.15 (r 0.550, bogie), +8.13 (r 0.550, bogie) | -6.15, +6.15 | 12.30 | 2.94 | 4.06 | 62,516 / 190,260 |
| `loco_electric_1966_a` | Heron | 1966 | 17.00 | -6.40 (r 0.575, bogie), -3.30 (r 0.575, bogie), +3.30 (r 0.575, bogie), +6.40 (r 0.575, bogie) | -4.85, +4.85 | 9.70 | 2.94 | 4.31 | 65,738 / 153,738 |
| `coach_1970_a` | Corridor coach, second class | 1970 | 23.00 | -7.55 (r 0.457, bogie), -4.95 (r 0.457, bogie), +4.95 (r 0.457, bogie), +7.55 (r 0.457, bogie) | -6.25, +6.25 | 12.50 | 2.94 | 3.94 | 76,394 / 143,994 |
| `emu_1970_a_cab` | Kittiwake | 1970 | 20.00 | -7.55 (r 0.460, bogie), -4.95 (r 0.460, bogie), +4.95 (r 0.460, bogie), +7.55 (r 0.460, bogie) | -6.25, +6.25 | 12.50 | 2.84 | 3.90 | 48,672 / 116,976 |
| `emu_1970_a_mid` | Kittiwake | 1970 | 20.00 | -7.55 (r 0.460, bogie), -4.95 (r 0.460, bogie), +4.95 (r 0.460, bogie), +7.55 (r 0.460, bogie) | -6.25, +6.25 | 12.50 | 2.84 | 3.83 | 48,936 / 124,448 |
| `emu_1970_a_cab_rear` | Kittiwake | 1970 | 20.00 | -7.55 (r 0.460, bogie), -4.95 (r 0.460, bogie), +4.95 (r 0.460, bogie), +7.55 (r 0.460, bogie) | +6.25, -6.25 | 12.50 | 2.84 | 3.90 | 48,672 / 116,976 |
| `hst_1995_a_power` | Peregrine | 1995 | 22.00 | -7.45 (r 0.460, bogie), -4.95 (r 0.460, bogie), +4.95 (r 0.460, bogie), +7.45 (r 0.460, bogie) | -6.20, +6.20 | 12.40 | 3.02 | 4.38 | 50,923 / 122,467 |
| `hst_1995_a_trailer` | Peregrine | 1995 | 18.70 | -7.25 (r 0.460, bogie), -4.75 (r 0.460, bogie), +4.75 (r 0.460, bogie), +7.25 (r 0.460, bogie) | -6.00, +6.00 | 12.00 | 2.92 | 4.09 | 38,056 / 105,528 |
| `hst_1995_a_power_rear` | Peregrine | 1995 | 22.00 | -7.45 (r 0.460, bogie), -4.95 (r 0.460, bogie), +4.95 (r 0.460, bogie), +7.45 (r 0.460, bogie) | +6.20, -6.20 | 12.40 | 3.02 | 4.38 | 50,923 / 122,467 |
| `maglev_2045_lead_a` | Swift | 2045 | 38.00 | none (maglev) | none | 0.00 | 3.70 | 3.61 | 104,008 / 104,008 |
| `maglev_2045_mid_a` | Swift | 2045 | 26.00 | none (maglev) | none | 0.00 | 3.70 | 3.61 | 79,804 / 79,804 |
| `maglev_2045_lead_a_rear` | Swift | 2045 | 38.00 | none (maglev) | none | 0.00 | 3.70 | 3.61 | 104,008 / 104,008 |

## Roster lines (content/vehicles.wbveh units: mm from the front)

```
vehicle loco_stream_1937_a
  length 13400
  bogie 2550 485 -1065 1065
  bogie 11700 560 0
  axle 5100 1015 driver
  axle 7230 1015 driver
  axle 9360 1015 driver
  guide 2550 11700
  years 1937 1955
vehicle tender_stream_1937_a
  length 8600
  bogie 2050 525 -1200 1200
  bogie 6550 525 -1200 1200
  guide 2050 6550
  years 1937 1955
vehicle coach_1935_a
  length 20000
  bogie 3750 525 -1200 1200
  bogie 16250 525 -1200 1200
  guide 3750 16250
  years 1934 1965
vehicle loco_diesel_1960_a
  length 20000
  bogie 3850 550 -1980 0 1980
  bogie 16150 550 -1980 0 1980
  guide 3850 16150
  years 1960 1995
vehicle loco_electric_1966_a
  length 17000
  bogie 3650 575 -1550 1550
  bogie 13350 575 -1550 1550
  guide 3650 13350
  years 1965 2000
vehicle coach_1970_a
  length 23000
  bogie 5250 457 -1300 1300
  bogie 17750 457 -1300 1300
  guide 5250 17750
  years 1966 2000
vehicle emu_1970_a_cab
  length 20000
  bogie 3750 460 -1300 1300
  bogie 16250 460 -1300 1300
  guide 3750 16250
  years 1968 2005
vehicle emu_1970_a_mid
  length 20000
  bogie 3750 460 -1300 1300
  bogie 16250 460 -1300 1300
  guide 3750 16250
  years 1968 2005
vehicle emu_1970_a_cab_rear
  length 20000
  bogie 16250 460 -1300 1300
  bogie 3750 460 -1300 1300
  guide 3750 16250
  years 1968 2005
vehicle hst_1995_a_power
  length 22000
  bogie 4800 460 -1250 1250
  bogie 17200 460 -1250 1250
  guide 4800 17200
  years 1994 2035
vehicle hst_1995_a_trailer
  length 18700
  bogie 3350 460 -1250 1250
  bogie 15350 460 -1250 1250
  guide 3350 15350
  years 1994 2035
vehicle hst_1995_a_power_rear
  length 22000
  bogie 17200 460 -1250 1250
  bogie 4800 460 -1250 1250
  guide 4800 17200
  years 1994 2035
vehicle maglev_2045_lead_a
  length 38000
  years 2040 0
vehicle maglev_2045_mid_a
  length 26000
  years 2040 0
vehicle maglev_2045_lead_a_rear
  length 38000
  years 2040 0
```
