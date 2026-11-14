/* Full screens and modals: main menu, new game, settings, pause menu, the network diagram, postcard mode,
   and the small prototype panel that lists every screen. */
(function () {
  "use strict";
  const { h, add, clear, icon, fmt, sfx, Stage, Theme, Keys, Btn, IBtn, Switch, Check, Seg, Slider, Select, Bar, Code, svg, Tabs, Menu, Pop, Snack, Modal, WM, CAPTURE, store, q } = UI;
  const Screens = (window.Screens = window.Screens || {});
  const sel = (list, value, width) => Select(list.map(l => ({ id: l, label: l })), value || list[0], null, width || 190);
  const Row = (label, hint, control) => h(".set-row", h(".col.grow", h("span.strong", label), hint && h("span.caption", hint)), control);
  const BigList = items => h(".big-list", items.map(it => {
    if (it === "-") return h(".sep-h");
    const b = h("button.big-item", { type: "button", disabled: it.disabled, cls: it.primary ? "is-on" : "" }, it.icon && icon(it.icon), it.thumb && h("span.shot", { style: { "background-image": "url(" + it.thumb + ")" } }),
      h(".col.grow", h("span.t", it.label), it.sub && h("span.caption", it.sub)), it.key && h("span.key", it.key));
    b.addEventListener("click", () => { sfx("ui.press"); it.on && it.on(); });
    return b;
  }));

  /* ---------------- Saved games (sample rows: the game lists its own files) ---------------- */
  const SAVES = [
    { name: "Autosave", auto: true, date: "14 May 1905", company: G.company.name, money: G.company.balance, real: "Today, 23:40", map: "Marlvale" },
    { name: "Before the viaduct", date: "2 Mar 1905", company: G.company.name, money: 61200, real: "Today, 22:15", map: "Marlvale" },
    { name: "First line open", date: "19 Sep 1904", company: G.company.name, money: 38450, real: "Yesterday, 21:02", map: "Marlvale" },
    { name: "Alderdale, a fresh start", date: "1 May 1905", company: "Alderdale Light Railway", money: 150000, real: "12 Nov, 19:30", map: "Alderdale" },
  ];
  const saveLine = s => s.date + " · " + s.company + " · " + fmt.money(s.money);

  /* ---------------- Main menu: the first screen, over the living world ---------------- */
  Screens.menu = function () {
    const last = SAVES[0];
    const m = Modal.open({ bare: true, body: h(".mainmenu.pane",
      h(".brand", icon("logo"), h(".col", h("span.wordmark", "Waybill"), h("span.caption", "Working title"))),
      h(".tagline", "A living model railway you run as a business, from 1850 to 2050."),
      BigList([
        { label: "Continue", sub: saveLine(last), key: "Enter", primary: true, thumb: G.world, on: () => m.close() },
        { label: "New game", key: "N", on: () => { close(); document.body.classList.add("in-menu"); Screens.newgame(); } },
        { label: "Load game", sub: SAVES.length + " saved games", key: "L", on: () => Screens.saves("load") },
        "-",
        { label: "Settings", key: "S", on: () => Screens.settings() },
        { label: "Credits", key: "C", on: () => Screens.credits() },
        { label: "Quit to desktop", key: "Q" },
      ]),
      h(".grow"), h(".caption.ver", "Version 0.2 · First Haul")) });
    m.el.classList.add("screen-left");
    document.body.classList.add("in-menu");       // no game is running behind the main menu: the HUD is gone
    const close = m.close; m.close = () => { document.body.classList.remove("in-menu"); close(); };
    return m;
  };

  /* ---------------- New game: one screen ---------------- */
  Screens.newgame = function () {
    let tier = "cozy", map = "marlvale", seed = 7;
    /* The six tiers as content/tiers.wbdata has them (the game reads that file; these are its numbers). */
    const RULES = [
      { id: "sandbox", name: "Sandbox", money: 0, build: 0, run: 0, upkeep: 0, income: 1000, auto: true, say: "Money without end and nothing to pay for. For building the railway you have in mind and watching it run." },
      { id: "cozy", name: "Cozy", money: 300000, build: 750, run: 750, upkeep: 0, income: 1150, auto: true, say: "Generous money, cheap to build and run, and towns that are glad of a railway. Every pound is counted; nothing hurries you." },
      { id: "easy", name: "Easy", money: 200000, build: 900, run: 900, upkeep: 500, income: 1050, auto: true, say: "Still kind, but track and buildings cost their upkeep." },
      { id: "medium", name: "Medium", money: 120000, build: 1000, run: 1000, upkeep: 1000, income: 1000, recall: 100, say: "Prices and fares as listed. A railway has to pay its way." },
      { id: "hard", name: "Hard", money: 80000, build: 1150, run: 1150, upkeep: 1250, income: 950, recall: 200, say: "Dearer to build and to run, thinner fares, and stations that start with little trust." },
      { id: "godlike", name: "Godlike", money: 50000, build: 1300, run: 1300, upkeep: 1500, income: 900, recall: 300, say: "Little money, high prices and nothing given back. For players who know the game well." },
    ];
    const share = (pm, zero, listed) => pm === 0 ? zero : pm === 1000 ? listed : Math.round(pm / 10) + "% of the list";
    const NAMES = ["Alderdale", "Thornwick", "Marshby Vale", "Ashcombe", "Westmere", "Linfold"];
    const facts = { // the plan section 7
      sandbox: ["Unlimited", "None", "Everything is free", "Always friendly"], cozy: ["£150,000 to start", "None", "All of it", "Forgiving"],
    };
    const factBox = h("dl.kv.facts"), tiers = h(".tier-pick"), cards = h(".mapcards");
    const preview = s => { const cv = h("canvas", { width: 472, height: 400 }); setTimeout(() => HUD.drawMap(cv, "map", s)); return cv; };
    const draw = () => {
      const r = RULES.find(t => t.id === tier);
      clear(tiers); add(tiers, Seg(RULES.map(t => ({ id: t.id, label: t.name })), tier, v => { tier = v; draw(); }), h("p.tier-say", r.say));
      clear(factBox); add(factBox, [
        ["Money to start", r.id === "sandbox" ? "Unlimited" : fmt.money(r.money)], ["Track, stations and trains", share(r.build, "Free", "At list prices")],
        ["Running a train", share(r.run, "Free", "At list prices")], ["Upkeep of track and buildings", share(r.upkeep, "None", "At list prices")],
        ["Fares and freight", r.income === 1000 ? "As listed" : (r.income > 1000 ? "+" : "\u2212") + Math.abs(r.income - 1000) / 10 + "%"],
        ["Trains stuck for each other", r.auto ? "The game frees them" : r.recall ? "Yours to free; a recall costs " + r.recall / 10 + "%" : "Yours to free"],
      ].map(([k, v]) => [h("dt", k), h("dd", v)]));
      clear(cards);
      const card = (id, title, sub, body) => { const b = h("button.mapcard", { type: "button", cls: id === map ? "is-on" : "" }, body, h(".col", h("span.t", title), h("span.caption", sub)));
        b.addEventListener("click", e => { if (e.target.closest(".field, .ibtn")) return; map = id; sfx("ui.toggle.on"); draw(); }); return b; };
      const seedField = h("label.field", { style: "width:92px" }, h("input", { value: String(seed) }));
      const roll = IBtn("replace", { cls: "sm", tip: { t: "Another county", d: "Rolls a new seed. The same seed always makes the same county." }, on: () => { seed = 1 + Math.floor(Math.random() * 9998); map = "county"; draw(); } });
      add(cards,
        card("marlvale", "Marlvale", "Three towns on a river. Every first game starts here.", h(".mapshot", preview(5))),
        card("county", NAMES[seed % NAMES.length], "A new county, made from a seed.", h(".mapshot", preview(seed), h(".seed-row", h("span.caption", "Seed"), seedField, roll))));
    };
    draw();
    const m = Modal.open({ title: "New game", iconName: "plus", width: 860, cls: "newgame",
      body: h(".two-col",
        h(".col", h(".sect", h(".sect-head", "Your company"), h("label.field", icon("edit"), h("input", { value: "Marlvale Railway" }))),
          h(".sect", h(".sect-head", "The county"), cards),
          h(".sect.flush", Row("Starting year", "Steam, gaslight and the penny post. Later years come with later builds.", h("span.strong.num.year", "1905")))),
        h(".col", h(".sect", h(".sect-head", "How it plays"), tiers), h(".sect", h(".sect-head", "What that means"), factBox))),
      onClose: () => document.body.classList.remove("in-menu"),
      foot: [Btn("Back", { cls: "ghost", key: "Esc", on: () => { m.close(); Screens.menu(); } }), h(".spacer"), h("span.caption", "A new county takes a few seconds to make."), Btn("Start", { cls: "primary lg", key: "Enter", on: () => m.close() })] });
    if (q.get("screen") === "newgame") document.body.classList.add("in-menu");
    return m;
  };

  /* ---------------- Saved games: load, or save under a name ---------------- */
  Screens.saves = function (mode) {
    mode = mode === "save" ? "save" : "load";
    let pick = 0;
    const list = h(".save-list");
    const draw = () => { clear(list); add(list, SAVES.map((s, i) => {
      const b = h("button.save-row", { type: "button", cls: i === pick ? "is-on" : "" }, h("span.shot", { style: { "background-image": "url(" + G.world + ")", "background-position": (20 + i * 22) + "% " + (30 + i * 13) + "%" } }),
        h(".col.grow", h(".row", h("span.t", s.name), s.auto && h("span.badge.quiet", "Auto")), h("span.caption", saveLine(s))),
        h(".col.right", h("span.caption", s.real), h("span.caption.t3", s.map)));
      b.addEventListener("click", () => { pick = i; sfx("ui.press"); draw(); });
      return b; })); };
    draw();
    const nameField = h("label.field.grow", icon("save"), h("input", { value: "Madderbridge to Elmby", placeholder: "Name this save" }));
    const m = Modal.open({ title: mode === "save" ? "Save game" : "Load game", iconName: mode === "save" ? "save" : "expand", width: 640, cls: "saves",
      body: [mode === "save" && h(".sect.save-new", h(".row", nameField, Btn("Save", { cls: "primary", key: "Enter", on: () => { m.close(); Snack.show({ iconName: "save", text: "Game saved", detail: "Madderbridge to Elmby", ms: 2500 }); } })),
        h("span.caption", "Or click a save below to write over it.")), list],
      foot: [Btn("Back", { cls: "ghost", key: "Esc", on: () => m.close() }), Btn("Delete", { cls: "ghost", icon: "trash", key: "Del" }), h(".spacer"),
        h("span.caption", mode === "save" ? "F5 saves at once, without asking." : "F9 loads the newest save at once."),
        mode === "save" ? Btn("Write over", { on: () => m.close() }) : Btn("Load", { cls: "primary", key: "Enter", on: () => m.close() })] });
    return m;
  };

  /* ---------------- Settings: applied at once, kept between runs ---------------- */
  Screens.settings = function (startTab) {
    let tab = startTab || "display";
    const scaleVal = h("span.strong.num", { style: "width:44px" }, Stage.user + "%");
    const vol = (v, unit) => { const out = h("span.strong.num", { style: "width:44px" }, v + (unit || "%")); return h(".row", { style: "width:220px" }, Slider({ value: v, onInput: x => (out.textContent = x + (unit || "%")) }), out); };
    const lvl = v => Seg([{ id: 0, label: "Low" }, { id: 1, label: "Medium" }, { id: 2, label: "High" }, { id: 3, label: "Ultra" }], v, null, "quiet");
    const pages = {
      display: () => [
        Row("Window", null, Seg([{ id: 0, label: "Full screen" }, { id: 1, label: "Borderless" }, { id: 2, label: "Window" }], 1, null, "quiet")),
        Row("Resolution", "In a borderless window the game uses the monitor's own.", sel(["2560 x 1440", "1920 x 1080", "3440 x 1440", "3840 x 2160"])),
        Row("Frame rate limit", null, sel(["Match the monitor", "30", "60", "120", "144", "No limit"])),
        Row("Vertical sync", "No tearing; a little more delay between the mouse and the picture.", Switch(true)),
      ],
      graphics: () => [
        Row("Overall", "Sets everything below. Change one and this reads Custom.", Seg([{ id: 0, label: "Low" }, { id: 1, label: "Medium" }, { id: 2, label: "High" }, { id: 3, label: "Ultra" }, { id: 4, label: "Custom" }], 2, null, "quiet")),
        Row("Shadows", "Sharper and further shadows cost the most of anything here.", lvl(2)),
        Row("Global illumination", "Light that bounces: the glow under trees and in station roofs.", lvl(2)),
        Row("Ground cover", "Grass, crops and wild flowers. Low leaves the fields nearly bare.", lvl(3)),
        Row("Life", "People, animals and birds about the county.", lvl(2)),
        Row("Anti-aliasing", "Smooth edges on rails, fences and roofs.", lvl(2)),
        Row("View distance", "How far away trees, houses and trains are still drawn.", lvl(3)),
      ],
      interface: () => [
        Row("Interface size", "From 75% to 150%. 100% is tuned for a 1440p monitor.", h(".row", { style: "width:220px" }, Slider({ min: 75, max: 150, step: 5, value: Stage.user, ticks: 3, onInput: v => { scaleVal.textContent = v + "%"; Stage.setUser(v); } }), scaleVal)),
        Row("Names in the world", "Towns read from far, stations from nearer. H hides them all for a moment.", Seg([{ id: 0, label: "Towns and stations" }, { id: 1, label: "Towns only" }, { id: 2, label: "None" }], 0, null, "quiet")),
        Row("Theme", "Both themes are the same interface in different colours.", Seg([{ id: "dark", label: "Dark" }, { id: "light", label: "Light" }], Theme.get(), t => Theme.set(t))),
        Row("Blur behind panels", "Turn off on slower graphics cards. Panels become solid.", Switch(!document.documentElement.classList.contains("no-blur"), on => document.documentElement.classList.toggle("no-blur", !on))),
      ],
      controls: () => {
        const groups = {};
        Keys.list.forEach(k => (groups[k.group] = groups[k.group] || []).push(k));
        const cam = [["Pan forward", "W"], ["Pan back", "S"], ["Pan left", "A"], ["Pan right", "D"], ["Turn left", "Q"], ["Turn right", "E"], ["Tilt up", "R"], ["Tilt down", "F"], ["Zoom in", "Z"], ["Zoom out", "X"], ["Default view", "Home"]];
        const cap = (label, combo) => h(".set-row.key-row", h("span.grow", label), h("button.keycap", { type: "button", tip: { t: "Change key", d: "Click, then press the new key. Esc keeps the old one." } }, (combo === "+" ? ["+"] : combo.split("+")).map(s => h("span.key", s))));
        return [
          Row("Edge scrolling", "Move the view when the pointer touches the screen edge.", Switch(false)),
          Row("Pan speed", null, vol(100)), Row("Turn speed", null, vol(100)), Row("Zoom speed", null, vol(100)),
          Row("Invert turning", "Dragging right turns the view left.", Switch(false)),
          Row("Invert zoom", "Wheel up moves away.", Switch(false)),
          h(".keys-head", "Camera"), cam.map(([l, k]) => cap(l, k)),
          Object.entries(groups).map(([g, list]) => [h(".keys-head", g), list.map(k => cap(k.label, k.combo))]),
        ];
      },
      game: () => [
        Row("Save automatically", "Autosaves are kept apart from your own saves; the last three stay.", sel(["Every month", "Every 3 months", "Every 6 months", "Every year", "Never"], "Every 3 months")),
        Row("Speed when a game opens", null, Seg([{ id: 0, label: "Paused" }, { id: 1, label: "Normal" }, { id: 2, label: "Fast" }], 1, null, "quiet")),
        Row("Speeds and distances", null, Seg([{ id: 0, label: "km/h, metres" }, { id: 1, label: "mph, yards" }], 0, null, "quiet")),
      ],
      audio: () => [Row("Everything", null, vol(80)), Row("Music", null, vol(70)), Row("Effects", "Trains, building, the interface.", vol(85)), Row("Ambience", "Towns, weather, birds.", vol(60))],
    };
    if (!pages[tab]) tab = "display";
    const page = h(".set-page");
    const show = () => { clear(page); add(page, pages[tab]()); page.scrollTop = 0; };
    const nav = h(".set-nav", [["display", "Display", "monitor"], ["graphics", "Graphics", "eye"], ["interface", "Interface", "select"], ["controls", "Controls", "keyboard"], ["game", "Game", "settings"], ["audio", "Audio", "sound"]].map(([id, label, ic]) => {
      const b = h("button.big-item", { type: "button", cls: id === tab ? "is-on" : "" }, icon(ic), h("span.t.grow", label));
      b.addEventListener("click", () => { tab = id; [...nav.children].forEach(c => c.classList.toggle("is-on", c === b)); sfx("ui.tab"); show(); });
      return b;
    }));
    show();
    const m = Modal.open({ title: "Settings", iconName: "settings", width: 760, cls: "settings", body: h(".set-grid", nav, page),
      foot: [Btn("Reset this tab", { cls: "ghost", icon: "undo" }), h(".spacer"), h("span.caption", "Changes apply at once and are kept."), Btn("Done", { cls: "primary", key: "Esc", on: () => m.close() })] });
    return m;
  };

  /* ---------------- Pause menu: Esc with nothing else open; the game stands still behind a blur ---------------- */
  Screens.pause = function () {
    const was = Game.speed; HUD.setSpeed(0);
    const m = Modal.open({ title: "Paused", iconName: "pause", width: 300, cls: "pausemenu", onClose: () => HUD.setSpeed(was || 1),
      body: BigList([
        { label: "Resume", key: "Esc", primary: true, on: () => m.close() },
        { label: "Save game", sub: "Last saved 3 minutes ago", key: "F5", on: () => Screens.saves("save") },
        { label: "Load game", key: "F9", on: () => Screens.saves("load") },
        { label: "Settings", key: "S", on: () => Screens.settings() },
        "-",
        { label: "Main menu", on: () => { m.close(); Screens.menu(); } },
        { label: "Quit to desktop" },
      ]) });
    return m;
  };

  /* ---------------- Credits: short and plain ---------------- */
  Screens.credits = function () {
    const P = (head, text) => h(".credit", h("span.sect-head", head), h("p", text));
    const m = Modal.open({ title: "Credits", iconName: "info", width: 520, cls: "credits",
      body: h(".credits-body",
        h(".brand.small", icon("logo"), h(".col", h("span.wordmark", "Waybill"), h("span.caption", "Working title · version 0.2, First Haul"))),
        P("Made by", "Directed and playtested by unxsist. Designed, written, modelled and programmed with Claude, an AI model made by Anthropic."),
        P("Made with", "Unreal Engine. The world is modelled with scripts in Blender. The typeface is Barlow, by Jeremy Tribby, under the SIL Open Font License."),
        P("Generated content", "Textures, icons, illustrations and concept pictures in this game were made with an AI image model, and the code and the 3D models were written with an AI model, under the direction of the people above. Nothing here is taken from another game."),
        P("With thanks", "To OpenTTD and the transport games before it, for decades of inspiration. Waybill is its own game: it shares none of their code, graphics, sounds or names."),
        h("p.caption.legal", "Unreal Engine is a trademark of Epic Games, Inc. Blender is a trademark of the Blender Foundation.")),
      foot: [h(".spacer"), Btn("Done", { cls: "primary", key: "Esc", on: () => m.close() })] });
    return m;
  };

  /* ---------------- Network diagram: the world as a clean line map, generated from the lines ---------------- */
  const NODES = { hollowbrook: [4, 3], millford: [9, 5], ashby: [13, 2], blackmoor: [7, 1], millford_power: [11, 7], fenwick: [5, 7], hollowbrook_mill: [2, 5], stonegate: [14, 7], millford_works: [12, 5], ashby_market: [15, 1] };
  Screens.diagram = function () {
    if (document.querySelector(".diagram")) return Modal.closeTop();
    const U = 86, ox = 300, oy = 150, W = 16 * U + ox, H = 9 * U + oy;
    const P = (id, off) => { const n = NODES[id]; return [ox + n[0] * U + off[0], oy + n[1] * U + off[1]]; };
    /* Each line is routed stop to stop with one 45 degree bend, then moved sideways into its own lane (a true
       offset of the whole polyline), so lines that share a stretch run side by side instead of on top of each other. */
    const paths = [], lanes = [0, 0, 1, -1, -1, 0, 1, 0];
    G.lines.forEach((l, i) => {
      const pts = [];
      l.stops.forEach((s, k) => {
        const p = P(s, [0, 0]);
        if (!k) return pts.push(p);
        const a = pts[pts.length - 1], dx = p[0] - a[0], dy = p[1] - a[1], diag = Math.min(Math.abs(dx), Math.abs(dy));
        const mid = i % 2 ? (Math.abs(dx) > Math.abs(dy) ? [p[0] - Math.sign(dx) * diag, a[1]] : [a[0], p[1] - Math.sign(dy) * diag])   // straight, then diagonal
          : [a[0] + Math.sign(dx) * diag, a[1] + Math.sign(dy) * diag];                                                                     // diagonal, then straight
        if (Math.hypot(mid[0] - a[0], mid[1] - a[1]) > 1 && Math.hypot(mid[0] - p[0], mid[1] - p[1]) > 1) pts.push(mid);
        pts.push(p);
      });
      const side = lanes[i % lanes.length] * 9, normal = (a, b) => { const len = Math.hypot(b[0] - a[0], b[1] - a[1]) || 1; return [-(b[1] - a[1]) / len, (b[0] - a[0]) / len]; };
      const moved = pts.map((p, k) => {
        const n1 = k ? normal(pts[k - 1], p) : normal(p, pts[k + 1]), n2 = k < pts.length - 1 ? normal(p, pts[k + 1]) : n1;
        const mx = n1[0] + n2[0], my = n1[1] + n2[1], len = Math.hypot(mx, my) || 1, cos = Math.max(0.5, (mx * n1[0] + my * n1[1]) / len);
        return [p[0] + (mx / len) * side / cos, p[1] + (my / len) * side / cos];
      });
      const d = moved.map((p, k) => (k ? "L" : "M") + p[0].toFixed(1) + " " + p[1].toFixed(1)).join(" ");
      paths.push(svg("path", { d, class: "dg-case" }), svg("path", { d, class: "dg-line", style: "stroke:var(--ln-" + l.colour + ")" }));
    });
    const used = [...new Set(G.lines.flatMap(l => l.stops))];
    const nodes = used.map(id => { const p = P(id, [0, 0]), n = G.lines.filter(l => l.stops.includes(id)).length;
      const t = svg("text", { x: p[0] + 18, y: p[1] - 16, class: "dg-name" + (n > 1 ? " hub" : "") }); t.textContent = G.places[id];
      return [svg("circle", { cx: p[0], cy: p[1], r: n > 2 ? 14 : n > 1 ? 11 : 6, class: "dg-stop" }), t]; });
    const legend = h(".dg-legend.pane", h(".sect-head", { style: "padding:0 10px;height:28px;margin:0" }, "Lines", h("span.more", G.lines.length)),
      G.lines.map(l => h("button.list-row.click", { type: "button", onclick: () => { m.close(); WM.open("line", l.id); } }, Code(l), h("span.name.grow", l.name), icon(l.cargo), h("span.num.t2", { style: "width:36px" }, fmt.pct(l.load)))));
    const body = h(".diagram", svg("svg", { width: "100%", height: "100%", viewBox: `0 0 ${W} ${H}`, preserveAspectRatio: "xMidYMid meet" }, paths, nodes), legend,
      h(".dg-bar.pane", icon("diagram"), h("span.strong", "Network diagram"), h("span.t2", G.company.name), h(".sep-v"),
        Seg([{ id: 0, label: "Lines" }, { id: 1, label: "Load" }, { id: 2, label: "Profit" }], 0, null, "quiet"), Btn("Back to the world", { key: "N", on: () => m.close() })));
    const m = Modal.open({ bare: true, body });
    m.el.classList.add("screen-full");
    return m;
  };

  /* ---------------- Postcard mode ---------------- */
  Screens.postcard = function () {
    if (document.body.classList.contains("hide-ui")) return;
    document.body.classList.add("hide-ui"); WM.list.forEach(w => (w.el.style.visibility = "hidden"));
    const out = () => { bar.remove(); document.body.classList.remove("hide-ui"); WM.list.forEach(w => (w.el.style.visibility = "")); removeEventListener("keydown", esc, true); };
    const esc = e => { if (e.key === "Escape") { e.stopPropagation(); out(); } };
    const lab = (t, v) => h(".col", { style: "width:150px" }, h("span.label", t), Slider({ value: v }));
    const bar = h(".postcard.pane", icon("camera"), h("span.strong", "Postcard"), h(".sep-v"), lab("Miniature blur", 60), lab("Focus height", 45), lab("Time of year", 37), lab("Lens", 30), h(".sep-v"),
      Btn("Take the picture", { cls: "primary", key: "Enter", on: () => { sfx("build.confirm"); out(); Snack.show({ iconName: "camera", text: "Postcard saved to your album", ms: 3000 }); } }), Btn("Back", { key: "Esc", on: out }));
    Stage.el.append(bar); addEventListener("keydown", esc, true);
  };

  /* ---------------- Prototype panel: not part of the game ---------------- */
  Screens.protoPanel = function () {
    const go = params => { const p = new URLSearchParams(location.search); Object.entries(params).forEach(([k, v]) => p.set(k, v)); location.search = p.toString(); };
    const b = h("button#proto.pane", { type: "button", tip: { t: "Prototype panel", d: "Every screen, the theme, the size and the era. Not part of the game.", side: "top" } }, "Prototype", icon("chevron_down", "s12"));
    b.addEventListener("click", () => Menu.open([
      { head: "Screens" },
      { icon: "vehicles", label: "Vehicle window", on: () => WM.open("vehicle", "e3") }, { icon: "expand", label: "Pinned live view", on: () => WM.open("liveview", "g7", { pinned: true }) },
      { icon: "lines", label: "Lines", key: "L", on: () => WM.open("lines") }, { icon: "edit", label: "Line editor", on: () => WM.open("line", "valley") },
      { icon: "station", label: "Station", on: () => WM.open("station", "hollowbrook") }, { icon: "town", label: "Town", on: () => WM.open("town", "hollowbrook") }, { icon: "industry", label: "Industry", on: () => WM.open("industry", "mill") },
      { icon: "why", label: "Why? inspector", on: () => Screens.why("station", { anchor: document.querySelector(".callout") }) },
      { icon: "vehicles", label: "Buy a vehicle", key: "V", on: () => WM.open("catalogue") }, { icon: "finances", label: "Finances", key: "B", on: () => WM.open("finances") }, { icon: "news", label: "The Gazette", key: "G", on: () => WM.open("gazette") },
      { icon: "diagram", label: "Network diagram", key: "N", on: () => Screens.diagram() }, { icon: "camera", label: "Postcard mode", key: "P", on: () => Screens.postcard() },
      "-", { icon: "home", label: "Main menu", on: () => Screens.menu() }, { icon: "plus", label: "New game", on: () => Screens.newgame() }, { icon: "settings", label: "Settings", on: () => Screens.settings() }, { icon: "pause", label: "Pause menu", key: "Esc", on: () => Screens.pause() },
      "-", { head: "Look" },
      { label: "Showcase layout (for stills)", checked: UI.DEMO, on: () => { const p = new URLSearchParams(location.search); if (UI.DEMO) p.delete("demo"); else p.set("demo", "1"); location.search = p.toString(); } },
      { label: "Dark theme", checked: Theme.get() === "dark", key: "F6", on: () => Theme.set("dark") }, { label: "Light theme", checked: Theme.get() === "light", key: "F6", on: () => Theme.set("light") },
      { label: "Interface size " + Stage.user + "%: smaller", key: "F3", on: () => Stage.setUser(Stage.user - 5) }, { label: "Interface size " + Stage.user + "%: larger", key: "F4", on: () => Stage.setUser(Stage.user + 5) },
      { label: "Show sound events", key: "F8", checked: document.body.classList.contains("show-sfx"), on: () => document.body.classList.toggle("show-sfx") },
      "-", { head: "Era (reloads)" },
      { label: "1905: steam", checked: G.year === 1905, on: () => go({ era: 1905 }) }, { label: "1960: the Gazette prints photographs", checked: G.year === 1960, on: () => go({ era: 1960 }) }, { label: "2040: maglev", checked: G.year === 2040, on: () => go({ era: 2040 }) },
      "-", { icon: "eye", label: "Component and icon gallery (new tab)", on: () => window.open("kit.html?theme=" + Theme.get()) },
      { icon: "undo", label: "Forget window positions", on: () => { localStorage.removeItem("waybill.ui.v1"); location.reload(); } },
    ], { anchor: b }));
    Stage.el.append(b);
  };
})();
