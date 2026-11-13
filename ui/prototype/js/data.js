/* Stand-in game state for the prototype. In the game every object here is a view-model filled from a
   simulation snapshot (docs/ui/unreal-implementation.md lists the fields per window). All names are our own. */
(function () {
  "use strict";
  const wave = (n, base, amp, seed, drift = 0) => Array.from({ length: n }, (_, i) =>
    Math.round(base + drift * i + amp * (Math.sin(i * 1.3 + seed) * 0.6 + Math.sin(i * 0.47 + seed * 2.1) * 0.4)));

  /* ---------------- 1905: steam ---------------- */
  const E1905 = {
    year: 1905, label: "1905", world: "img/world_1905.jpg",
    date: { d: 14, m: 4, y: 1905 }, season: "spring", yearFrac: 0.37, nextSeason: "Summer begins in 18 days.",
    company: { name: "Hollowbrook & Western", balance: 48250, yearChange: 6420, loan: 20000, maxLoan: 60000, interest: 4, value: 126400, founded: 1898 },
    goal: { title: "Connect Ashby to your network", done: 2, of: 3, reward: 2000, steps: ["Build a station in Ashby", "Lay track from Millford to Ashby", "Run a passenger train to Ashby"] },
    unit: { speed: "km/h", power: "hp" },
    lines: [
      { id: "valley", code: "V", name: "Valley Line", colour: 1, cargo: "passengers", mode: "rail", vehicles: 5, load: 72, profit: 4310, trend: wave(12, 340, 90, 1, 6), stops: ["hollowbrook", "millford", "ashby"], headway: 21, issue: "Too few trains: passengers wait up to 21 days." },
      { id: "coal", code: "C", name: "Coal Branch", colour: 12, cargo: "coal", mode: "rail", vehicles: 3, load: 88, profit: 5870, trend: wave(12, 470, 60, 2, 9), stops: ["blackmoor", "millford_power"], headway: 14 },
      { id: "loop", code: "M", name: "Millford Loop", colour: 2, cargo: "passengers", mode: "rail", vehicles: 4, load: 66, profit: 1120, trend: wave(12, 120, 70, 3, -2), stops: ["millford", "fenwick", "hollowbrook"], headway: 12 },
      { id: "mail", code: "X", name: "Mail Express", colour: 3, darkInk: true, cargo: "mail", mode: "rail", vehicles: 2, load: 91, profit: 2460, trend: wave(12, 200, 40, 4, 4), stops: ["hollowbrook", "ashby"], headway: 18 },
      { id: "harvest", code: "H", name: "Harvest Run", colour: 4, cargo: "grain", mode: "rail", vehicles: 3, load: 58, profit: 1930, trend: wave(12, 150, 120, 5, 3), stops: ["fenwick", "hollowbrook_mill"], headway: 16 },
      { id: "quarry", code: "Q", name: "Quarry Line", colour: 6, cargo: "iron_ore", mode: "rail", vehicles: 3, load: 41, profit: -640, trend: wave(12, -30, 60, 6, -6), stops: ["stonegate", "millford_works"], headway: 25, issue: "Running at a loss: trains leave less than half full." },
      { id: "dairy", code: "D", name: "Dairy Run", colour: 7, cargo: "food", mode: "rail", vehicles: 2, load: 77, profit: 860, trend: wave(12, 70, 30, 7, 2), stops: ["fenwick", "millford"], headway: 20 },
      { id: "omnibus", code: "A", name: "Ashby Omnibus", colour: 5, cargo: "passengers", mode: "road", vehicles: 4, load: 63, profit: 380, trend: wave(12, 30, 25, 8, 1), stops: ["ashby", "ashby_market"], headway: 6 },
    ],
    vehicles: {
      e3: {
        id: "e3", name: "Express No. 3", kind: "steam", model: "Kestrel 4-4-0", line: "valley", state: "running", stateText: "Running to Millford", eta: "Arrives in 4 days",
        speed: 64, maxSpeed: 104, load: 126, cap: 180, unit: "passengers", income: 1840, costs: 412, profitLast: 2260, reliability: 96, age: 2, life: 22,
        legPos: 0.42, leg: 0, live: { u: 0.625, v: 0.478, zoom: 1.0 },
        consist: [{ t: "loco", w: 34, name: "Kestrel 4-4-0" }, { t: "tender", w: 20, name: "Tender" }, { t: "car", name: "Coach 1", load: 38, cap: 45 }, { t: "car", name: "Coach 2", load: 34, cap: 45 }, { t: "car", name: "Coach 3", load: 31, cap: 45 }, { t: "car", name: "Coach 4", load: 23, cap: 45 }],
        cargo: [{ cargo: "passengers", amount: 81, to: "Millford" }, { cargo: "passengers", amount: 45, to: "Ashby" }],
        history: [{ y: 1903, profit: 1320 }, { y: 1904, profit: 2260 }, { y: 1905, profit: 1428, partial: true }],
        log: [["14 May", "Left Hollowbrook with 126 passengers"], ["9 May", "Arrived at Hollowbrook, earned £184"], ["2 May", "Serviced at Millford depot"], ["24 Apr", "Arrived at Ashby, earned £212"]],
        why: { cause: "Express No. 3 is on its way to Millford and running on time.", detail: "It left Hollowbrook today with 126 of 180 seats taken. Nothing is holding it up.", fixes: [{ label: "Follow this train", icon: "follow" }, { label: "Open Valley Line", icon: "lines", open: ["line", "valley"] }] },
      },
      g7: {
        id: "g7", name: "Goods No. 7", kind: "steam", model: "Bramble 0-6-0", line: "coal", state: "waiting", stateText: "Waiting for a full load", eta: "12 days at Blackmoor Colliery",
        speed: 0, maxSpeed: 56, load: 86, cap: 120, unit: "t coal", income: 2130, costs: 388, profitLast: 2480, reliability: 91, age: 6, life: 24,
        legPos: 0, leg: 0, live: { img: "img/live_goods_1905.jpg" },
        consist: [{ t: "loco", w: 30, name: "Bramble 0-6-0" }, { t: "tender", w: 20, name: "Tender" }, { t: "car", name: "Coal wagon 1", load: 20, cap: 20 }, { t: "car", name: "Coal wagon 2", load: 20, cap: 20 }, { t: "car", name: "Coal wagon 3", load: 20, cap: 20 }, { t: "car", name: "Coal wagon 4", load: 20, cap: 20 }, { t: "car", name: "Coal wagon 5", load: 6, cap: 20 }, { t: "car", name: "Coal wagon 6", load: 0, cap: 20 }],
        cargo: [{ cargo: "coal", amount: 86, to: "Millford power station" }],
        history: [{ y: 1903, profit: 2210 }, { y: 1904, profit: 2480 }, { y: 1905, profit: 1742, partial: true }],
        log: [["2 May", "Arrived at Blackmoor Colliery, started loading"], ["26 Apr", "Arrived at Millford power station, earned £412"]],
        why: { cause: "Goods No. 7 has waited 12 days because Coal Branch tells its trains to leave only when full.", detail: "The colliery fills about 7 t a day, and two trains are sharing it. This one still needs 34 t.", fixes: [{ label: "Send it on its way now", icon: "running", primary: true }, { label: "Let Coal Branch trains leave after 10 days", icon: "waiting" }, { label: "Open Coal Branch", icon: "lines", open: ["line", "coal"] }] },
      },
    },
    lineVehicles: {
      valley: [["Express No. 1", "running", "Running to Ashby", 82, 2140], ["Express No. 2", "loading", "Loading at Millford", 54, 1980], ["Express No. 3", "running", "Running to Millford", 70, 1840, "e3"], ["Express No. 4", "running", "Running to Hollowbrook", 91, 2310], ["Local No. 9", "broken", "Broken down near Ashby", 38, 620]],
      coal: [["Goods No. 6", "running", "Running to Millford power station", 100, 2390], ["Goods No. 7", "waiting", "Waiting for a full load", 72, 2130, "g7"], ["Goods No. 8", "loading", "Loading at Blackmoor Colliery", 31, 1350]],
    },
    places: {
      hollowbrook: "Hollowbrook", millford: "Millford", ashby: "Ashby", blackmoor: "Blackmoor Colliery", millford_power: "Millford power station", fenwick: "Fenwick Farm",
      hollowbrook_mill: "Hollowbrook Mill", stonegate: "Stonegate Quarry", millford_works: "Millford Ironworks", ashby_market: "Ashby Market",
    },
    station: {
      id: "hollowbrook", name: "Hollowbrook", town: "Hollowbrook", built: 1898, platforms: 2, lines: ["valley", "loop", "mail"],
      cargo: [
        { cargo: "passengers", name: "Passengers", waiting: 84, unit: "", rating: 64, was: 78, causes: [["Trains call every 21 days", -14], ["Fast, new trains", 9], ["84 people are waiting", -6], ["Station has a waiting room", 5]] },
        { cargo: "mail", name: "Mail", waiting: 32, unit: "bags", rating: 81, was: 76, causes: [["Trains call every 18 days", 6], ["Mail leaves within a week", 8]] },
        { cargo: "goods", name: "Goods", waiting: 0, unit: "crates", rating: null, causes: [] },
      ],
      accepts: ["passengers", "mail", "food", "goods"],
      why: { cause: "Fewer people use Hollowbrook station because Valley Line trains call only every 21 days.", detail: "84 passengers are waiting and the rating has dropped from 78% to 64% this year. One more train brings the wait down to about 16 days.", fixes: [{ label: "Add a train to Valley Line", icon: "plus", cost: "£4,600", primary: true, toast: "Express No. 6 bought for Valley Line" }, { label: "Open Valley Line", icon: "lines", open: ["line", "valley"] }, { label: "Show Hollowbrook station", icon: "station", open: ["station", "hollowbrook"] }] },
    },
    town: {
      id: "hollowbrook", name: "Hollowbrook", population: 1240, growth: 38, houses: 212, mood: "Growing steadily", opinion: 72, opinionText: "The council likes you",
      history: wave(12, 1100, 12, 2, 13),
      wants: [
        { cargo: "passengers", name: "Passenger service", state: "ok", text: "412 travellers a month, 71% carried" },
        { cargo: "mail", name: "Mail service", state: "ok", text: "96 bags a month, 80% carried" },
        { cargo: "food", name: "Food", state: "missing", text: "Not delivered. Food lets the town grow past 1,500." },
        { cargo: "goods", name: "Goods", state: "missing", text: "Not delivered. Shops would open on Market Square." },
      ],
      request: { text: "The council asks for a direct train to Ashby.", reward: 2000, due: "before 1 Jan 1906" },
      why: { cause: "Hollowbrook is growing by about 3 houses a month because you carry its passengers and mail.", detail: "It will stop at around 1,500 inhabitants unless food is delivered. The nearest source is Fenwick Farm dairy.", fixes: [{ label: "Plan a food line from Fenwick Farm", icon: "lines", primary: true }, { label: "Show what the town wants", icon: "town", open: ["town", "hollowbrook"] }] },
    },
    industry: {
      id: "mill", name: "Hollowbrook Mill", type: "Flour mill", icon: "industry", opened: 1871, workers: 18,
      accepts: [{ cargo: "grain", name: "Grain", amount: 96, unit: "t", want: 120, from: "Harvest Run" }],
      produces: [{ cargo: "flour", name: "Flour", amount: 48, unit: "t", carried: 0, by: null }],
      history: wave(12, 40, 8, 3, 0.8),
      note: "At 120 t of grain a month the mill adds a second pair of stones and makes 20% more flour.",
      why: { cause: "Hollowbrook Mill makes 48 t of flour a month and none of it is carried away.", detail: "No line picks up flour here. Millford bakery pays about £118 per 10 t delivered.", fixes: [{ label: "Plan a flour line to Millford", icon: "lines", primary: true }, { label: "Show Harvest Run", icon: "lines", open: ["line", "harvest"] }] },
    },
    catalogueTitle: "Locomotives",
    catalogue: [
      { id: "wren", name: "Wren 2-4-0 tank", role: "Branch lines and local trains", price: 2400, speed: 64, power: 320, pull: 120, running: 340, reliability: 88, life: 20, since: 1893, thumb: 0, owned: 3 },
      { id: "bramble", name: "Bramble 0-6-0 goods", role: "Heavy, slow freight", price: 3100, speed: 56, power: 520, pull: 280, running: 410, reliability: 91, life: 24, since: 1898, thumb: 1, owned: 8 },
      { id: "kestrel", name: "Kestrel 4-4-0 express", role: "Fast passenger and mail trains", price: 4600, speed: 104, power: 780, pull: 220, running: 560, reliability: 94, life: 22, since: 1905, thumb: 2, owned: 5, isNew: true },
    ],
    catalogueImg: "img/catalogue_1905.jpg", pullUnit: "t", kindIcon: "steam",
    wagons: [["passengers", "Panelled coach", "45 passengers", 520], ["mail", "Mail van", "60 bags", 480], ["coal", "Coal wagon", "20 t", 260], ["grain", "Grain hopper", "18 t", 290], ["goods", "Goods van", "14 crates", 340]],
    finance: {
      years: [1901, 1902, 1903, 1904, 1905],
      rows: [
        ["Passengers", [4120, 5360, 6890, 8240, 3980], "in"], ["Mail", [860, 1140, 1620, 2210, 1040], "in"], ["Freight", [3240, 5180, 7460, 9870, 4720], "in"], ["Subsidies", [0, 1500, 0, 2000, 0], "in"],
        ["Running costs", [-2980, -3840, -4720, -5630, -2260], "out"], ["Maintenance", [-640, -820, -1040, -1310, -540], "out"], ["New vehicles", [-3100, -4600, -5500, -7700, 0], "out"],
        ["Construction", [-2840, -3960, -2210, -4180, -420], "out"], ["Loan interest", [-1200, -1200, -1000, -800, -100], "out"],
      ],
      balance: [8200, 6960, 8460, 11160, 48250],
    },
    news: {
      masthead: "The Hollowbrook Gazette", issue: "Sunday 14 May 1905", picture: "img/news_1905.jpg", pictureKind: "Engraving",
      stories: [
        { kicker: "Railways", headline: "New express engine enters service", lead: "The Kestrel 4-4-0 is the fastest locomotive yet seen in the valley.", body: ["Works engineers say the new engine will run at 104 km/h with four coaches behind it, a quarter faster than anything on Hollowbrook rails today.", "It costs £4,600 and is available from any depot. Older express engines can be replaced as they come in for service."], action: { label: "See it in the catalogue", open: ["catalogue"] }, picture: true },
        { kicker: "Towns", headline: "Millford passes 2,000 inhabitants", lead: "The council credits the railway and asks for more trains.", body: ["Millford has grown by 240 people in two years. The new streets north of the river will want a station of their own before long."], action: { label: "Show Millford", open: ["town", "hollowbrook"] } },
        { kicker: "Business", headline: "Subsidy offered for grain to Hollowbrook Mill", lead: "The first company to carry 200 t earns double pay for a year.", body: ["The miller has grain enough for one pair of stones and wants a second. The offer stands until the end of the year."], action: { label: "Show the mill", open: ["industry", "mill"] } },
      ],
    },
    labels: [
      { kind: "town", u: 0.232, v: 0.318, icon: "town", text: "Hollowbrook", n: "1,240", open: ["town", "hollowbrook"], tip: "Town" },
      { kind: "station", u: 0.322, v: 0.438, icon: "station", text: "Hollowbrook", n: "64%", warn: true, open: ["station", "hollowbrook"], tip: "Station" },
      { kind: "industry", u: 0.662, v: 0.245, icon: "industry", text: "Hollowbrook Mill", open: ["industry", "mill"], tip: "Industry" },
      { kind: "vehicle", u: 0.608, v: 0.405, code: "valley", text: "Express No. 3", open: ["vehicle", "e3"], tip: "Train" },
    ],
    callout: { u: 0.368, v: 0.517, text: "Passengers are waiting too long", why: "station" },
    minimap: { seed: 7 },
  };

  /* ---------------- 2040: maglev. Same structure, different content: the interface does not change. ---------------- */
  const clone = o => JSON.parse(JSON.stringify(o));
  const E2040 = clone(E1905);
  Object.assign(E2040, {
    year: 2040, label: "2040", world: "img/world_2040.jpg", date: { d: 14, m: 4, y: 2040 },
    company: { name: "Hollowbrook & Western", balance: 18462000, yearChange: 1284000, loan: 4000000, maxLoan: 20000000, interest: 3, value: 61800000, founded: 1898 },
    goal: { title: "Carry 1 million passengers this year", done: 412, of: 1000, unitK: true, reward: 500000, steps: [] },
    catalogueTitle: "Maglev trains", catalogueImg: "img/catalogue_2040.jpg", pullUnit: "seats", kindIcon: "maglev",
    catalogue: [
      { id: "halcyon", name: "Halcyon R2 regional", role: "Frequent stops, quick acceleration", price: 1900000, speed: 320, power: 6400, pull: 240, running: 86000, reliability: 97, life: 30, since: 2031, thumb: 0, owned: 6 },
      { id: "meridian", name: "Meridian X4 express", role: "Long, fast intercity runs", price: 3400000, speed: 520, power: 12800, pull: 380, running: 142000, reliability: 98, life: 30, since: 2040, thumb: 1, owned: 0, isNew: true },
      { id: "atlas", name: "Atlas F6 freight", role: "Containers at passenger speeds", price: 2800000, speed: 280, power: 9600, pull: 48, pullUnit: "containers", running: 118000, reliability: 96, life: 35, since: 2036, thumb: 2, owned: 2 },
    ],
    wagons: [["passengers", "Halcyon centre car", "80 seats", 420000], ["passengers", "Meridian centre car", "95 seats", 610000], ["goods", "Atlas container car", "8 containers", 380000], ["mail", "Parcel pod", "400 parcels", 290000]],
  });
  E2040.unit = { speed: "km/h", power: "kW" };
  const rename = { valley: ["Valley Maglev", "maglev"], coal: ["Freight Corridor", "maglev"], loop: ["Millford Metro", "electric"], mail: ["Parcel Express", "electric"], harvest: ["Agri Shuttle", "electric"], quarry: ["Stonegate Freight", "electric"], dairy: ["Fresh Link", "truck"], omnibus: ["Ashby Tram", "tram"] };
  E2040.lines.forEach((l, i) => {
    l.name = rename[l.id][0]; l.kind = rename[l.id][1]; l.profit *= 310; l.trend = l.trend.map(v => v * 310); l.vehicles += 3;
    if (l.id === "coal") { l.cargo = "goods"; } if (l.id === "quarry") l.cargo = "steel";
    if (l.id === "dairy" || l.id === "omnibus") l.mode = "road";
  });
  E2040.lines[0].issue = "Too few trains: passengers wait up to 9 minutes at peak times.";
  Object.assign(E2040.vehicles.e3, {
    name: "Meridian No. 3", kind: "maglev", model: "Meridian X4", speed: 486, maxSpeed: 520, load: 312, cap: 380, income: 584000, costs: 96400, profitLast: 742000, reliability: 98, age: 1, life: 30,
    live: { u: 0.605, v: 0.468, zoom: 1.0 },
    consist: [{ t: "loco", w: 40, name: "Meridian X4 lead car" }, { t: "car", name: "Car 2", load: 82, cap: 95 }, { t: "car", name: "Car 3", load: 88, cap: 95 }, { t: "car", name: "Car 4", load: 79, cap: 95 }, { t: "loco", w: 40, name: "Meridian X4 rear car", load: 63 }],
    cargo: [{ cargo: "passengers", amount: 204, to: "Millford" }, { cargo: "passengers", amount: 108, to: "Ashby" }],
    history: [{ y: 2039, profit: 742000 }, { y: 2040, profit: 487600, partial: true }],
    log: [["14 May", "Left Hollowbrook with 312 passengers"], ["14 May", "Arrived at Hollowbrook, earned £18,400"], ["13 May", "Serviced at Millford depot"]],
  });
  E2040.vehicles.e3.why.cause = "Meridian No. 3 is on its way to Millford and running on time.";
  E2040.vehicles.e3.why.detail = "It left Hollowbrook today with 312 of 380 seats taken. Nothing is holding it up.";
  E2040.vehicles.e3.why.fixes[1].label = "Open Valley Maglev";
  Object.assign(E2040.vehicles.g7, { name: "Atlas No. 7", kind: "maglev", model: "Atlas F6", stateText: "Waiting for a full load", eta: "40 minutes at Blackmoor Terminal", unit: "containers", load: 34, cap: 48, live: { u: 0.30, v: 0.42, zoom: 1.0 } });
  E2040.vehicles.g7.why.cause = "Atlas No. 7 has waited 40 minutes because Freight Corridor tells its trains to leave only when full.";
  E2040.vehicles.g7.why.detail = "The terminal loads about one container a minute, and two trains are sharing it. This one still needs 14.";
  E2040.vehicles.g7.why.fixes[1].label = "Let Freight Corridor trains leave after 30 minutes";
  E2040.vehicles.g7.why.fixes[2].label = "Open Freight Corridor";
  E2040.lineVehicles.valley = [["Meridian No. 1", "running", "Running to Ashby", 82, 612000], ["Meridian No. 2", "loading", "Boarding at Millford", 54, 548000], ["Meridian No. 3", "running", "Running to Millford", 82, 584000, "e3"], ["Meridian No. 4", "running", "Running to Hollowbrook", 91, 630000], ["Halcyon No. 9", "broken", "Broken down near Ashby", 38, 96000]];
  E2040.station.cargo[0].causes = [["Trains call every 9 minutes", -14], ["Fast, new trains", 9], ["840 people are waiting", -6], ["Station has a concourse", 5]];
  E2040.station.cargo[0].waiting = 840;
  E2040.station.why.cause = "Fewer people use Hollowbrook station because Valley Maglev trains call only every 9 minutes at peak times.";
  E2040.station.why.detail = "840 passengers are waiting and the rating has dropped from 78% to 64% this year. One more train brings the wait down to about 7 minutes.";
  E2040.station.why.fixes[0] = { label: "Add a train to Valley Maglev", icon: "plus", cost: "£3,400,000", primary: true, toast: "Meridian No. 6 bought for Valley Maglev" };
  E2040.station.why.fixes[1].label = "Open Valley Maglev";
  E2040.town.population = 48600; E2040.town.growth = 620; E2040.town.houses = 9840;
  E2040.places.blackmoor = "Blackmoor Terminal"; E2040.places.millford_power = "Millford Logistics Park";
  E2040.finance.years = [2036, 2037, 2038, 2039, 2040];
  E2040.finance.rows.forEach(r => (r[1] = r[1].map(v => v * 310)));
  E2040.finance.balance = [9200000, 11400000, 13900000, 17178000, 18462000];
  E2040.news = {
    masthead: "The Hollowbrook Gazette", issue: "Monday 14 May 2040", picture: "img/news_2040.jpg", pictureKind: "Photograph",
    stories: [
      { kicker: "Railways", headline: "Meridian X4 maglev enters service", lead: "The first train to cross the valley at more than 500 km/h goes on sale today.", body: ["The Meridian X4 seats 380 and runs at 520 km/h on existing guideways. Its builders promise the lowest running cost per seat of any maglev.", "It costs £3,400,000 and is available from any depot. Older express sets can be replaced as they come in for service."], action: { label: "See it in the catalogue", open: ["catalogue"] }, picture: true },
      { kicker: "Towns", headline: "Millford passes 80,000 inhabitants", lead: "The council credits the maglev and asks for a second station.", body: ["Millford has grown by 6,000 people in two years. The new district north of the river wants a stop of its own."], action: { label: "Show Millford", open: ["town", "hollowbrook"] } },
      { kicker: "Business", headline: "Subsidy offered for container traffic to the coast", lead: "The first company to carry 2,000 containers earns double pay for a year.", body: ["The port authority wants lorries off the valley road. The offer stands until the end of the year."], action: { label: "Show Freight Corridor", open: ["line", "coal"] } },
    ],
  };
  E2040.labels = [
    { kind: "town", u: 0.232, v: 0.318, icon: "town", text: "Hollowbrook", n: "48,600", open: ["town", "hollowbrook"], tip: "Town" },
    { kind: "station", u: 0.322, v: 0.438, icon: "station", text: "Hollowbrook", n: "64%", warn: true, open: ["station", "hollowbrook"], tip: "Station" },
    { kind: "vehicle", u: 0.60, v: 0.405, code: "valley", text: "Meridian No. 3", open: ["vehicle", "e3"], tip: "Train" },
  ];
  E2040.callout = { u: 0.40, v: 0.525, text: "Passengers are waiting too long", why: "station" };

  /* ---------------- 1960: only the Gazette differs here (a photograph instead of an engraving) ---------------- */
  const E1960 = clone(E1905);
  Object.assign(E1960, { year: 1960, label: "1960", date: { d: 14, m: 4, y: 1960 } });
  E1960.news = {
    masthead: "The Hollowbrook Gazette", issue: "Saturday 14 May 1960", picture: "img/news_1960.jpg", pictureKind: "Photograph",
    stories: [
      { kicker: "Railways", headline: "First diesel express leaves Hollowbrook", lead: "The Sabre diesel cuts the run to Millford by a third and needs no water stops.", body: ["Crowds lined the platform ends to watch the new locomotive pull out past the steam engine it replaces.", "It costs £86,000 and is available from any depot. Steam engines can be replaced as they come in for service."], action: { label: "See it in the catalogue", open: ["catalogue"] }, picture: true },
      { kicker: "Towns", headline: "Millford passes 20,000 inhabitants", lead: "New estates north of the river ask for a bus to the station.", body: ["The council offers £12,000 towards a bus service that meets every train."], action: { label: "Show Millford", open: ["town", "hollowbrook"] } },
      { kicker: "Business", headline: "Road hauliers undercut the Coal Branch", lead: "Lorries now carry a fifth of Blackmoor's coal.", body: ["Faster turnarounds at the colliery would win the traffic back."], action: { label: "Show Coal Branch", open: ["line", "coal"] } },
    ],
  };

  window.ERAS = { 1905: E1905, 1960: E1960, 2040: E2040 };
  /* A third vehicle, so two vehicle windows can be pinned side by side: a copy of the express under its own name. */
  Object.values(window.ERAS).forEach(e => {
    const v = clone(e.vehicles.e3), row = e.lineVehicles.valley[3];
    row[2] = "Running to " + e.places.ashby; row[5] = "e4";
    Object.assign(v, { id: "e4", name: row[0], stateText: row[2], eta: "Arrives in 6 days", load: Math.round((v.cap * row[3]) / 100), leg: 1, legPos: 0.55 });
    v.why.cause = v.why.cause.replace(e.vehicles.e3.name, v.name).replace("Millford", "Ashby");
    e.vehicles.e4 = v;
  });
  const y = new URLSearchParams(location.search).get("era");
  window.G = window.ERAS[y] || E1905;
  G.line = id => G.lines.find(l => l.id === id);

  /* Line colours: names and codes for the palette in tokens.css. */
  window.LINE_COLOURS = [null, "Signal red", "Sky", "Sun", "Jade", "Violet", "Apricot", "Cyan", "Rose", "Navy", "Mint", "Umber", "Slate", "Chalk", "Ink"];

  /* The difficulty tiers, from the plan section 7. */
  window.TIERS = [
    { id: "cozy", name: "Cozy", text: "Generous money, no interest, no bankruptcy and no breakdowns. Undo gives everything back. Build and watch." },
    { id: "easy", name: "Easy", text: "Comfortable money and a bailout if things go wrong. Rivals exist but leave you alone." },
    { id: "medium", name: "Medium", text: "The game as intended: real competition, rare breakdowns, councils with opinions. Undo refunds part of the cost." },
    { id: "hard", name: "Hard", text: "Tight money, aggressive rivals, strict councils and recessions. Mistakes cost you." },
    { id: "godlike", name: "Godlike", text: "Brutal money, ruthless rivals, hostile councils, fast bankruptcy. No refunds, no mercy." },
    { id: "sandbox", name: "Sandbox", text: "A separate mode: unlimited money and nothing that can go wrong. For building the layout of your dreams.", sep: true },
  ];
})();
