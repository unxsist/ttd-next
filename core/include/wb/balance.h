// Balance constants of slice 1 ("Lay, run, earn"). One place, so they are easy to find and
// tune; they move into data under content/ when balance work starts. The numbers come from
// docs/mechanics (01, 02, 03, 05, 06, 07, 08, 11, 12).
#pragma once

#include "wb/types.h"

namespace wb::balance {

// ---- Money -----------------------------------------------------------------
// What a new company starts with (the Cozy tier). The sum behind it is in docs/core/api.md,
// "Starting money": about three times what a first line between two towns costs.
constexpr i64 kStartMoney = 150000;

// ---- Track kinds (docs/core/api.md 17.3) ----------------------------------------
constexpr i64 kPriceWires = 120;        // per tile layer: overhead wires
constexpr i64 kPriceHighSpeed = 500;    // per tile layer: relaid for high speed (wires included)
constexpr i64 kPriceGuidewayFactor = 4; // a maglev guideway costs this many times ordinary track
// ---- The elevated guideway (docs/core/api.md 17.8; the era bible 7.6) ----------------------
constexpr i32 kGuideHeightM = 9;         // its running surface stands this high where nothing below asks for more
constexpr i32 kGuideBandLowM = 7;        // the drag holds its level while the running surface stays this high over the ground ...
constexpr i32 kGuideBandHighM = 12;      // ... and no higher than this (more where clearance asks), changing it at a steady grade
constexpr i32 kGuideBeamMm = 1940;       // the beam's depth below the running surface
constexpr i32 kGuideOverMm = 6000;       // room under the beam over unwired track, roads and stations
// Over wired track (electric and high speed): the catenary's messenger hangs at 6.75 m, its masts and
// cantilevers reach 7.30 m (docs/art/asset-contract.md, the guideway): the beam's underside 7.35 m up,
// a running surface of 9.3 m; where a lineside pylon stands there, 9.7 m (its bracket hangs 2.32 m).
constexpr i32 kGuideOverWiresMm = 7350;
constexpr i32 kGuideLinesideWiresMm = 9700; // running surface over the rail, a lineside pylon on wired track
constexpr bool rail_wired(u8 kind) { return kind == 1 || kind == 2; } // kRailElectric, kRailHighSpeed
constexpr i32 kGuidePylonMaxM = 28;      // a pylon carries the running surface at most this high above its foot
constexpr i32 kGuidePylonBaseM = 10;     // ... and costs more for every metre above this
constexpr i32 kGuideOverBuildingM = 3;   // room between the beam and a building it passes over
constexpr i32 kGuideOverBuildingMaxM = 12; // the tallest building it passes over (houses, terraces, low blocks; never towers)
constexpr i32 kGuideNearMinRadiusMm = 200000; // near a guideway station its curves may be this tight (trains slow there)
constexpr i32 kGuideNearStationTiles = 125;   // ... within this many tiles (1 km)
constexpr i32 kGuideMaxSpanTiles = 4;    // pylons at most 32 m apart
constexpr i32 kGuideMinRadiusMm = 400000; // a guideway turns only on big curves of at least this radius (the Swift's)
constexpr i64 kPriceGuideBeamPerKm = 40000; // beams: 320 a straight tile, a little over three times plain track
constexpr i64 kPriceGuidePylon = 700;
constexpr i64 kPriceGuidePylonPerM = 80;  // for each metre of pylon above kGuidePylonBaseM
constexpr i64 kPriceGuidePylonWater = 1800;
// A pylon's price: taller ones (over houses and gardens) cost more for every metre above kGuidePylonBaseM.
constexpr i64 guide_pylon_price(i32 height_m, bool water) {
    return (water ? kPriceGuidePylonWater : kPriceGuidePylon) + (height_m > kGuidePylonBaseM ? (height_m - kGuidePylonBaseM) * kPriceGuidePylonPerM : 0);
}
constexpr i32 kStationPlazaTiles = 2;      // an elevated station's roof and piers: this many tiles each side of its platform
constexpr i64 kPricePlazaTile = 150;       // and their ground: cleared, paved, the piers' footings
constexpr i64 kPriceClearPerson = 60;      // a town's building cleared for it: for each of its people ...
constexpr i64 kPriceClearTile = 250;       // ... and each tile it stands on
constexpr i64 kUpkeepGuidePiece = 16;
constexpr i32 kUpkeepRailPermille[4] = {1000, 1500, 2000, 3000}; // upkeep of track by its kind

// ---- Path signals (spec 04) --------------------------------------------------
constexpr i64 kPriceSignal = 60;        // per signal (a two-way pair is two)
constexpr i64 kSignalMarginMm = 1500;   // a train held at a signal stops this far before its node
constexpr i64 kFitMarginMm = 2000;      // ... and must stand this far clear of a junction behind it
constexpr i64 kLeadTicks = 60;          // it asks for more track this long before its brakes would come on
constexpr int kExtendSteps = 4;         // signals a fast train may take in one tick
constexpr u32 kHeadOnScan = 200;        // pieces looked at beyond a signal for a train coming the other way
constexpr u32 kDeadlockCheck = 30;      // ticks between looks for trains waiting for each other
constexpr u32 kDeadlockAfter = 300;     // ... all of them for at least this long
constexpr u32 kAutoResolveTicks = 600;  // on tiers that do, the game frees a ring this long after finding it

// ---- Land and undo -----------------------------------------------------------
constexpr i32 kFoundationMax = 2;       // a building's footprint may be this many metres out of level (a foundation)
constexpr i64 kTerraformUnit = 150;     // per corner moved one metre (spec 01)
constexpr u32 kUndoKeep = 64;           // undo records kept per company

// ---- Time ------------------------------------------------------------------
constexpr u32 kMonthTicks = 3000;  // an economy month: 100 s
constexpr u32 kYearTicks = 36000;  // twelve of them

// ---- Earthworks, bridges, tunnels (spec 01) -----------------------------------
constexpr i32 kFillMax = 6;        // a formation may stand this far above the ground at a corner
constexpr i32 kCutMax = 6;         // ... or this far below it
constexpr i32 kBoreCoverMin = 3;   // ground over a tunnel floor, at every corner
constexpr i32 kDeckHeightMax = 40;
constexpr i32 kUnderRail = 7;      // a deck over track on the ground
constexpr i32 kUnderRoad = 6;      // a deck over a road (docs/mechanics/19 4.1)
constexpr i32 kUnderWater = 2;     // a deck over water
constexpr i32 kBoreHeadroom = 7;   // a bore under anything built on the ground

// ---- Building prices (spec 02 4.8, spec 06 4.1) --------------------------------
constexpr i64 kPriceStraight = 100;
constexpr i64 kPriceDiagonal = 71;
constexpr i64 kRelayPercent = 50;   // relaying a piece on a new formation (docs/mechanics/19 4.5): half its price, plus the new earthworks
constexpr i64 kPriceTurnout = 150;   // per pair of pieces of one tile that share a node
constexpr i64 kPriceDiamond = 100;   // the two straights crossing
constexpr i64 kEarthUnit = 40;       // per corner-level of fill or cut
constexpr i64 kTunnelTile = 900;     // times (100 + 2k) / 100, k tiles from the nearer mouth
constexpr i64 kTunnelPortal = 1500;  // per end of a bore run
constexpr i64 kPricePlatformTile = 400;
constexpr i64 kPriceDepot = 1500;
constexpr i64 kSalvagePercent = 20;  // of the piece price, on removal
constexpr i64 kWaterFactorPercent = 150; // a deck tile standing in water
// Water (docs/mechanics/15-water.md)
constexpr i64 kCanalTile = 450;
constexpr i64 kLockBase = 2500;
constexpr i64 kLockPerMetre = 900;
constexpr i64 kLockTile = 300;
constexpr i64 kQuayTile = 700;
constexpr i64 kShipyard = 2000;
constexpr i64 kUpkeepCanalTile = 6;   // per economy year
constexpr i64 kUpkeepLock = 40;
constexpr i64 kUpkeepQuayTile = 20;
constexpr i64 kUpkeepShipyard = 150;

// ---- Upkeep per economy year (spec 12 4.6) and start -----------------------------
constexpr i64 kUpkeepPiece = 4;
constexpr i64 kUpkeepTurnout = 10;
constexpr i64 kUpkeepDeck = 20;
constexpr i64 kUpkeepBore = 25;
constexpr i64 kUpkeepPlatformTile = 20;
constexpr i64 kUpkeepDepot = 150;

// ---- The drag tool's taste (spec 02 4.10): not charged, only steers the profile ----
constexpr i64 kProfileLevelCost = 150; // per level climbed or descended
constexpr i64 kProfileBendCost = 200;  // per change of gradient

// ---- Stations (spec 06) -------------------------------------------------------
constexpr i32 kReachTiles = 12;        // how far a platform tile collects and delivers
constexpr i32 kAcceptMin = 100;        // acceptance points a station needs to accept a cargo
constexpr i32 kSitePlanksPoints = 50;  // a town building site in reach takes planks (spec 09 7.3)
constexpr i32 kIndustryOpenChance = 150; // per mille, once an economy month: an industry opens where its type is short (spec 09 7.6)
constexpr i32 kComfortBase = 100;      // units that can wait without anyone minding ...
constexpr i32 kComfortPlatformTile = 40; // ... plus this per platform tile
constexpr u32 kRatingPeriod = 150;
constexpr i32 kRatingStep = 8;
constexpr i32 kRatingStart = 700;      // Cozy; tiers arrive with slice 3
constexpr i32 kRatingFloor = 400;
constexpr u32 kLapseTicks = 36000;     // an unserved cargo is forgotten after a year
constexpr i32 kExpectedSpeedMmS = 20556; // 74 km/h: what customers expect of a train in 1905

// ---- Towns (spec 08 4.5) ------------------------------------------------------
constexpr u32 kGenPeriod = 300;        // houses offer passengers and mail ten times a month
constexpr i32 kPaxRate = 600;          // per mille per person per month
constexpr i32 kMailRate = 150;
constexpr i32 kTownReachTiles = 64;    // a house belongs to the nearest town within this distance (a town's plan reaches about 50)
// Town growth (spec 08 4.4, 4.6, the Cozy tier).
constexpr i32 kGrowUnit = 600;         // thousandths of a growth step a month, scaled by size and service
constexpr i32 kNaturalService = 150;   // the service of a town nobody serves, per mille
constexpr i32 kServicePassengers = 600; // per mille, all its passengers carried
constexpr i32 kServiceMail = 200;
constexpr i32 kServiceWant = 150;      // its want met last month
constexpr u32 kWantPopulation = 300;   // a town this big wants flour ...
constexpr u32 kWantPeople = 20;        // ... a tonne a month for every this many people
constexpr i32 kGrowPlots = 8;          // a house goes on one of the nearest this many plots

// ---- Lines and loading (spec 11) -----------------------------------------------
constexpr u32 kLoadStep = 30;
constexpr u32 kDwellMin = 150;
constexpr u32 kDwellMax = 600;

// ---- Payment (spec 07) ----------------------------------------------------------
constexpr i64 kMinPaidM = 160;         // deliveries pay from 20 tiles

// ---- Destinations and transfers (docs/mechanics/15, docs/core/api.md 19) ----------------
constexpr i64 kDemandD0Tiles = 128;        // attraction halves at this distance (1 km)
constexpr i64 kDemandRefAttraction = 400;  // a destination this attractive brings a full share
constexpr i64 kDemandMaxShare = 3000;      // per mille: all destinations together at most triple the volume
constexpr i64 kDemandSelfTiles = 8;        // the distance of a trip within a town
constexpr i64 kDemandFreightSize = 1000;   // the size of a place that takes freight
constexpr i64 kRouteDetourPermille = 1250; // the way is this much longer than the straight line
constexpr i64 kRouteDwellTicks = 450;      // a stop on the way
constexpr i64 kRouteBoardTicks = 600;      // getting on: fewer changes win a tie
constexpr i64 kLegSharePermille = 750;     // a leg that ends in a change earns this share of its progress
constexpr int kTopDestinations = 8;        // destinations a place keeps for the screen
constexpr int kTopIndustryDestinations = 4; // ... an industry (a region has a thousand of them)
constexpr u32 kPacketWindowTicks = 900;    // cargo arriving this close together, going the same way, waits as one packet
constexpr i32 kGiveUpPatiences = 4;       // cargo that has waited this many times its patience at a station gives up

// ---- Trains (spec 03 4.7, spec 05 4.2) -------------------------------------------
constexpr u32 kReverseTicks = 150;     // the driver changes ends
constexpr u32 kRunRoundTicks = 450;    // the engine runs round its train
constexpr u32 kWreckTicks = 1400;      // a wreck blocks the line this long (about two weeks) before it is cleared
constexpr i64 kCrashClearPerVehicle = 1500; // clearing a crash: per vehicle of the wreck
constexpr i32 kReverseCostMm = 240000; // routing: what turning round is worth in track length
constexpr i32 kRunRoundCostMm = 160000;
constexpr i32 kClaimCostMm = 24000;    // routing: a piece another train holds
constexpr i32 kPlatformBusyMm = 400000; // routing: a platform another train stands at or is bound for
constexpr i32 kDepotSpeedMmS = 4167;   // 15 km/h while leaving a depot
constexpr i32 kDesignLifeYears = 30;   // economy years; a train's value falls to a tenth over this (spec 10 4.6)

} // namespace wb::balance
