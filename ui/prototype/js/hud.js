/* The HUD: top bar, build bar with its options strip, mini-map, world labels and callouts, news and undo.
   Widgets: TopBar, BuildBar, ToolOptions, MiniMap, WorldLabel, WorldCallout, NewsToast, UndoSnack. */
(function () {
  "use strict";
  const { h, add, clear, icon, fmt, sfx, Stage, Theme, Keys, Btn, IBtn, Seg, Bar, Code, roll, flash, Tabs, Menu, Pop, Toast, Snack, WM, CAPTURE } = UI;

  const Game = (window.Game = {
    speed: 1, balance: G.company.balance, yearChange: G.company.yearChange, date: { ...G.date }, frac: G.yearFrac,
    tool: null, option: null, undo: [], redo: [], whyMode: false,
  });

  /* ---------------- Tools: one build bar. Digits pick a tool, Q W E R T pick its options. ---------------- */
  const TOOLS = [
    { id: "track", icon: "track", name: "Track", key: "1", desc: "Drag to lay track. Bridges and tunnels are added where the land needs them.", unit: "tile", price: 120,
      options: [["track", "Lay track", "Drag from one tile to another."], ["bridge", "Bridge", "Force a bridge between two points."], ["tunnel", "Tunnel", "Bore a tunnel through a hill."], ["signals", "Signals along the track", "Place signals every few tiles while you drag."], ["remove", "Remove track", "Drag over track to take it up."]] },
    { id: "station", icon: "station", name: "Station", key: "2", desc: "Place platforms on straight track. Drag to make them longer or add more.", unit: "platform tile", price: 340,
      options: [["station", "Platforms", "Drag along track."], ["plus", "Add a building", "Waiting room, goods shed, footbridge."], ["remove", "Remove", "Take away platforms."]] },
    { id: "signals", icon: "signals", name: "Signals", key: "3", desc: "Click on track to place a signal. Trains reserve a path up to the next one.", unit: "signal", price: 90,
      options: [["signals", "Place a signal", "Click on track."], ["eye", "Show reserved paths", "See which track each train has claimed."], ["remove", "Remove", "Click a signal to take it away."]] },
    { id: "depot", icon: "depot", name: "Depot", key: "4", desc: "Trains are bought, serviced and replaced here. Place it beside track.", unit: "depot", price: 1800,
      options: [["depot", "Rail depot", "Place beside track."], ["truck", "Road depot", "Place beside a road."]] },
    { id: "road", icon: "road", name: "Road", key: "5", desc: "Drag to build roads. Bus and lorry stops go on any straight piece.", unit: "tile", price: 60,
      options: [["road", "Build road", "Drag from one tile to another."], ["bus", "Bus stop", "Click on a road."], ["truck", "Lorry bay", "Click beside a road."], ["bridge", "Bridge", "Force a bridge."], ["remove", "Remove road", "Drag over road."]] },
    { id: "land", icon: "raise_land", name: "Landscape", key: "6", desc: "Raise, lower or level the land. Drag for a larger area.", unit: "tile", price: 45,
      options: [["raise_land", "Raise", "Click or drag."], ["lower_land", "Lower", "Click or drag."], ["level_land", "Level", "Drag: everything goes to the height where you started."]] },
    { id: "trees", icon: "trees", name: "Trees", key: "7", desc: "Plant trees. Towns like them.", unit: "tree", price: 12,
      options: [["trees", "Plant", "Click or drag."], ["remove", "Clear", "Drag to clear trees."]] },
    { id: "remove", icon: "remove", name: "Remove", key: "8", desc: "Clear anything you own. You get part of the cost back.", unit: "tile", price: 30,
      options: [["remove", "Clear an area", "Drag over what you want gone."]] },
  ];
  const PANELS = [
    { id: "vehicles", icon: "vehicles", name: "Vehicles", key: "V", desc: "Buy and compare vehicles.", open: () => WM.toggle("catalogue") },
    { id: "lines", icon: "lines", name: "Lines", key: "L", desc: "Every line, its vehicles and its profit.", open: () => WM.toggle("lines") },
    { id: "finances", icon: "finances", name: "Finances", key: "B", desc: "Income, costs and the loan, year by year.", open: () => WM.toggle("finances") },   // B, "the books": F and R tilt the camera
    { id: "gazette", icon: "news", name: "The Gazette", key: "G", desc: "The news, and what it means for you.", open: () => WM.toggle("gazette") },
    { id: "diagram", icon: "diagram", name: "Network diagram", key: "N", desc: "See the whole network as a clean line map.", open: () => window.Screens.diagram() },
  ];
  const OPT_KEYS = ["Q", "W", "E", "R", "T"];

  /* ---------------- Top bar ---------------- */
  function TopBar() {
    const c = G.company;
    const bal = h("span.figure"), chg = h("span.change");
    const date = h("span.date"), year = h(".yearbar", h("i"), h("i"), h("i"), h("i"));
    const speed = Seg([
      { id: 0, icon: "pause", tip: { t: "Pause", k: "Space", d: "You can still build while paused." } },
      { id: 1, icon: "play", tip: { t: "Normal speed", k: "Space" } },
      { id: 2, icon: "fast", tip: { t: "Fast", k: "+", d: "Three times normal speed." } },
      { id: 3, icon: "fastest", tip: { t: "Fastest", k: "+", d: "As fast as your computer allows." } },
    ], Game.speed, v => setSpeed(v, true), "speed");
    const goal = G.goal, goalPct = (goal.done / goal.of) * 100;
    const bar = h("#topbar.pane",
      h(".tb.left",
        h("button.tb-btn.company", { tip: { t: c.name, d: "Company overview: value, history and headquarters." }, onclick: () => WM.toggle("finances") }, icon(window.ICON_HAS_LOGO ? "logo" : "lines", "s20"), h("span.name", c.name)),
        h(".sep-v"),
        h("button.tb-btn.money", { tip: { t: "Finances", k: "B", d: "Balance now, and profit so far this year." }, onclick: () => WM.toggle("finances") }, bal, chg)),
      h(".tb.centre",
        h("button.tb-btn.when", { tip: { t: "Spring", d: G.nextSeason + " Farms deliver most grain in late summer.", x: "Year length|20 minutes" } }, icon(G.season, "s16"), h(".col", date, year)),
        speed),
      h(".tb.right",
        h("button.tb-btn.goal", { tip: { t: "Next goal", d: goal.title + ". Reward " + fmt.money(goal.reward) + ". Goals are suggestions, never deadlines." }, onclick: e => goalMenu(e.currentTarget) },
          icon("flag", "s16"), h("span.ell", goal.title), h("span.t2", goal.unitK ? goal.done + "k / " + goal.of / 1000 + "m" : goal.done + " / " + goal.of), Bar(goalPct, "acc")),
        h(".sep-v"),
        Game.whyBtn = IBtn("why", { tip: { t: "Why?", k: "F1", d: "Click, then click anything in the world to have it explained." }, on: () => setWhyMode(!Game.whyMode) }),
        IBtn("bell", { badge: "3", tip: { t: "Notifications", d: "Three things want your attention." }, on: (e, b) => notifications(b) }),
        IBtn("camera", { tip: { t: "Postcard mode", k: "P", d: "Hide the interface and take a picture." }, on: () => window.Screens.postcard() }),
        IBtn("menu", { tip: { t: "Menu", k: "Esc" }, on: () => window.Screens.pause() })));
    Game.ui = { bal, chg, date, year, speed };
    roll(bal, Game.balance, fmt.money); drawChange(); drawDate();
    return bar;
  }
  function drawChange() { const el = Game.ui.chg; el.textContent = fmt.money(Game.yearChange, true); el.className = "change " + fmt.signCls(Game.yearChange); }
  function drawDate() {
    Game.ui.date.textContent = fmt.date(Game.date);
    [...Game.ui.year.children].forEach((seg, i) => {
      const f = Math.max(0, Math.min(1, Game.frac * 4 - i));
      seg.style.setProperty("--f", f * 100 + "%"); seg.classList.toggle("now", f > 0 && f < 1);
    });
  }
  function money(delta, why) {
    Game.balance += delta; Game.yearChange += delta;
    roll(Game.ui.bal, Game.balance, fmt.money); drawChange();
    flash(Game.ui.bal, delta >= 0 ? "flash-pos" : "flash-neg");
    sfx(delta >= 0 ? "money.in" : "money.out");
  }
  function setSpeed(v, quiet) {
    const was = Game.speed; Game.speed = v; Game.ui.speed.set(v);
    document.body.classList.toggle("paused", v === 0);
    if (!quiet) sfx(v === 0 ? "time.pause" : was === 0 ? "time.resume" : "time.speed"); else sfx(v === 0 ? "time.pause" : "time.speed");
  }
  const DAYS = [31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31];
  function tick() {
    if (!Game.speed) return;
    const d = Game.date;
    if (++d.d > DAYS[d.m]) { d.d = 1; if (++d.m > 11) { d.m = 0; d.y++; } }
    Game.frac = (DAYS.slice(0, d.m).reduce((a, b) => a + b, 0) + d.d) / 365;
    drawDate();
    if (d.d % 5 === 0) money(Math.round((60 + Math.random() * 220) * (G.year > 2000 ? 310 : 1)));
  }
  function goalMenu(anchor) {
    const g = G.goal;
    Pop.open([h(".pop-head", icon("flag"), "Next goal", IBtn("close", { cls: "sm", on: () => Pop.close() })), h(".cause", g.title),
      h(".detail", "Reward " + fmt.money(g.reward) + ". Goals are suggestions: nothing happens if you ignore them."),
      g.steps.length ? h(".steps", g.steps.map((s, i) => h(".step", { cls: i < g.done ? "done" : "" }, icon(i < g.done ? "check" : "arrow_right", "s14"), s))) : null], { anchor, width: 300 });
  }
  function notifications(anchor) {
    Menu.open([{ head: "Notifications" },
      { icon: "warning", label: "Hollowbrook: passengers are waiting too long", on: () => window.Screens.why("station") },
      { icon: "broken", label: G.lineVehicles.valley[4][0] + " has broken down", on: () => WM.open("line", "valley") },
      { icon: "new", label: G.catalogue.find(v => v.isNew).name + " is now on sale", on: () => WM.open("catalogue") },
      "-", { icon: "news", label: "Open the Gazette", key: "G", on: () => WM.open("gazette") }], { anchor });
  }
  function setWhyMode(on) {
    Game.whyMode = on; Game.whyBtn.classList.toggle("is-on", on); document.body.classList.toggle("why-mode", on);
    if (on) { setTool(null); Snack.show({ iconName: "why", cls: "acc", text: "Why? mode", detail: "Click a train, a station, a town or an industry.", ms: 5000 }); sfx("why.open"); }
  }

  /* ---------------- Build bar and tool options ---------------- */
  let toolBtns = {}, optsEl, costEl, hintEl;
  function BuildBar() {
    const bar = h("#toolbar.pane");
    const tool = (t, on) => {
      const b = h("button.tool", { type: "button", tip: { t: t.name, k: t.key, d: t.desc, x: t.price ? "Cost|" + fmt.money(t.price) + " per " + t.unit : null, side: "top" } }, icon(t.icon, "s24"), h("span.k", t.key));
      b.addEventListener("click", on); toolBtns[t.id] = b; return b;
    };
    add(bar,
      tool({ id: "select", icon: "select", name: "Select", key: "Esc", desc: "Click things in the world to open them. Right-click puts any tool away." }, () => setTool(null)),
      h(".sep-v"), TOOLS.map(t => tool(t, () => setTool(Game.tool === t.id ? null : t.id))),
      h(".sep-v"), PANELS.map(p => tool(p, () => { sfx("ui.press"); p.open(); })));
    toolBtns.select.classList.add("is-on");
    return bar;
  }
  function ToolOptions() {
    costEl = h("span.cost"); hintEl = h("span.hint");
    optsEl = h("#toolopts.pane", { hidden: true });
    return optsEl;
  }
  function setTool(id, opt) {
    const t = TOOLS.find(x => x.id === id) || null;
    if (Game.tool && !t) sfx("tool.cancel"); else if (t) sfx("tool.select");
    Game.tool = t ? t.id : null; Game.option = t ? (opt || 0) : null;
    Object.entries(toolBtns).forEach(([k, b]) => b.classList.toggle("is-on", t ? k === t.id : k === "select"));
    document.body.classList.toggle("tool-on", !!t);
    document.body.dataset.tool = t ? (t.id === "remove" || t.options[Game.option][0] === "remove" ? "remove" : "build") : "";
    if (t) setWhyModeOff();
    if (!t) { optsEl.hidden = true; return; }
    clear(optsEl);
    add(optsEl, h(".opts", t.options.map((o, i) => {
      const b = h("button.opt", { type: "button", cls: i === Game.option ? "is-on" : "", tip: { t: o[1], k: OPT_KEYS[i], d: o[2], side: "top" } }, icon(o[0], "s20"), h("span.k", OPT_KEYS[i]));
      b.addEventListener("click", () => setTool(t.id, i));
      return b;
    })), h(".sep-v"), h(".readout", { tip: { t: "Cost as you go", d: "Drag to build. Hold Shift to see the cost before anything is built. Right-click puts the tool away.", side: "top" } }, h("span.what", t.options[Game.option][1]), costEl));
    showCost(0);
    optsEl.hidden = false;
    if (!CAPTURE) optsEl.animate([{ opacity: 0, transform: "translate(-50%, 6px)" }, { opacity: 1, transform: "translate(-50%, 0)" }], { duration: 140, easing: "cubic-bezier(.16,.84,.24,1)" });
  }
  function setWhyModeOff() { if (Game.whyMode) { Game.whyMode = false; Game.whyBtn.classList.remove("is-on"); document.body.classList.remove("why-mode"); } }
  function toolPrice() { const t = TOOLS.find(x => x.id === Game.tool); return t ? t.price * (G.year > 2000 ? 240 : 1) : 0; }
  function showCost(n) {
    const t = TOOLS.find(x => x.id === Game.tool); if (!t) return;
    clear(costEl);
    if (!n) add(costEl, h("b", fmt.money(toolPrice())), " per " + t.unit);
    else add(costEl, h("b", n + " " + t.unit + (n > 1 ? "s" : "")), " · ", h("b.total", fmt.money(n * toolPrice())), n * toolPrice() > Game.balance ? h("span.neg", " not enough money") : null);
  }

  /* Dragging in the world with a tool: a guide line, a running cost at the pointer, then a confirmation with undo. */
  function worldDrag(worldEl) {
    let start = null, ghost = null, tag = null, count = 0;
    worldEl.addEventListener("pointerdown", e => {
      if (e.button !== 0 || !Game.tool) return;
      start = Stage.pt(e); count = 0; worldEl.setPointerCapture(e.pointerId);
      ghost = h(".dragline"); tag = h(".dragtag.pane-over"); add(Stage.el, ghost, tag);
    });
    worldEl.addEventListener("pointermove", e => {
      if (!start) return;
      const p = Stage.pt(e), dx = p.x - start.x, dy = p.y - start.y, len = Math.hypot(dx, dy), n = Math.max(1, Math.round(len / 28));
      Object.assign(ghost.style, { left: start.x + "px", top: start.y + "px", width: len + "px", transform: "rotate(" + Math.atan2(dy, dx) + "rad)" });
      if (n !== count) { count = n; sfx("build.drag"); showCost(n); clear(tag); add(tag, h("b", fmt.money(-n * toolPrice())), h("span.t2", n + (n > 1 ? " tiles" : " tile"))); }
      Object.assign(tag.style, { left: p.x + 16 + "px", top: p.y + 14 + "px" });
    });
    const end = e => {
      if (!start) return;
      ghost.remove(); tag.remove(); start = null;
      if (e.type === "pointerup" && count > 0) {
        built(count);
        const p = Stage.pt(e), ping = h(".ping", { style: { left: p.x + "px", top: p.y + "px" } });   // the small "done" ring where the build ended
        Stage.el.append(ping); setTimeout(() => ping.remove(), 500);
      }
      showCost(0);
    };
    worldEl.addEventListener("pointerup", end); worldEl.addEventListener("pointercancel", end);
    worldEl.addEventListener("contextmenu", e => { e.preventDefault(); if (Game.tool) setTool(null); else if (Game.whyMode) setWhyMode(false); });
    worldEl.addEventListener("click", e => { if (Game.whyMode && !Game.tool) { setWhyMode(false); window.Screens.why("town", { x: Stage.pt(e).x, y: Stage.pt(e).y }); } });
  }
  function built(n) {
    const t = TOOLS.find(x => x.id === Game.tool), cost = n * toolPrice(), removing = document.body.dataset.tool === "remove";
    const what = removing ? "Removed " + n + " " + t.unit + (n > 1 ? "s" : "") : t.options[Game.option][1] + ": " + n + " " + t.unit + (n > 1 ? "s" : "");
    const action = { what, cost: removing ? -Math.round(cost * 0.4) : cost };
    Game.undo.push(action); Game.redo = [];
    money(-action.cost); sfx(removing ? "build.remove" : "build.confirm");
    Snack.show({ iconName: "check", cls: "pos", text: what, detail: fmt.money(-action.cost, true), action: { label: "Undo", key: "Ctrl+Z", on: undo } });
  }
  function undo() {
    const a = Game.undo.pop();
    if (!a) return Snack.show({ iconName: "undo", text: "Nothing to undo", ms: 2500 }), sfx("ui.error");
    Game.redo.push(a); money(a.cost); sfx("build.undo");
    Snack.show({ iconName: "undo", text: "Undone: " + a.what, detail: fmt.money(a.cost, true) + " refunded in full", action: { label: "Redo", key: "Ctrl+Y", on: redo }, ms: 5000 });
  }
  function redo() {
    const a = Game.redo.pop();
    if (!a) return sfx("ui.error");
    Game.undo.push(a); money(-a.cost); sfx("build.redo");
    Snack.show({ iconName: "redo", text: "Redone: " + a.what, detail: fmt.money(-a.cost, true), action: { label: "Undo", key: "Ctrl+Z", on: undo }, ms: 5000 });
  }

  /* ---------------- Mini-map: drawn from data by code, as the engine will draw it from the simulation ---------------- */
  function MiniMap() {
    const cv = h("canvas", { width: 472, height: 400 });
    let mode = UI.store.get("mapMode", "map");
    const draw = () => drawMap(cv, mode);
    const tabs = Tabs([{ id: "map", label: "Map" }, { id: "lines", label: "Lines" }, { id: "cargo", label: "Cargo" }, { id: "owner", label: "Owners" }], mode, id => { mode = id; UI.store.set("mapMode", id); draw(); }, "mini");
    const el = h("#minimap.pane", h(".mm-head", tabs, h(".grow"),
      IBtn("minus", { cls: "sm", tip: "Zoom out" }), IBtn("plus", { cls: "sm", tip: "Zoom in" }), IBtn("expand", { cls: "sm", tip: { t: "Full map", k: "M" }, on: () => window.Screens.diagram() })),
      h(".mm-view", cv, h(".mm-frame")));
    Theme.listeners.push(draw);
    setTimeout(draw);
    return el;
  }
  function rng(seed) { let s = seed >>> 0; return () => ((s = (s * 1664525 + 1013904223) >>> 0) / 4294967296); }
  function drawMap(cv, mode, seed) {
    const c = cv.getContext("2d"), W = cv.width, H = cv.height, dark = Theme.get() === "dark", css = getComputedStyle(document.documentElement);
    const col = n => css.getPropertyValue("--ln-" + n).trim();
    const r = rng(seed || G.minimap.seed);       // another seed: another county (the new game screen's previews)
    const layer = N => { const g = Array.from({ length: (N + 1) * (N + 1) }, () => r()); return (x, y) => {
      const gx = (x / W) * N, gy = (y / H) * N, x0 = Math.floor(gx), y0 = Math.floor(gy), fx = gx - x0, fy = gy - y0;
      const sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy), at = (i, j) => g[Math.min(N, j) * (N + 1) + Math.min(N, i)];
      return (at(x0, y0) * (1 - sx) + at(x0 + 1, y0) * sx) * (1 - sy) + (at(x0, y0 + 1) * (1 - sx) + at(x0 + 1, y0 + 1) * sx) * sy; }; };
    const n1 = layer(4), n2 = layer(9), n3 = layer(22);
    const river = x => H * (0.66 + 0.10 * Math.sin((x / W) * 4.4 + 0.4) - 0.26 * (x / W));
    const hgt = new Float32Array(W * H);
    for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
      const valley = Math.min(1, Math.abs(y - river(x)) / (H * 0.42));
      hgt[y * W + x] = (n1(x, y) * 0.6 + n2(x, y) * 0.3 + n3(x, y) * 0.1) * (0.35 + 0.65 * valley);
    }
    const plain = mode !== "map", img = c.createImageData(W, H), d = img.data;
    const mix = (a, b, t) => a + (b - a) * Math.max(0, Math.min(1, t));
    for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
      const i = y * W + x, e = hgt[i], shade = 1 + ((hgt[i - 1] || e) - (hgt[i + W + 1] || e)) * 9;
      const wet = Math.max(0, 1 - Math.abs(y - river(x)) / 7);
      let R, Gc, B;
      if (plain) { const v = dark ? 34 + e * 30 : 232 - e * 34; R = v * shade; Gc = (v + 2) * shade; B = (v + 7) * shade; if (wet) { R = mix(R, dark ? 44 : 176, wet * 2); Gc = mix(Gc, dark ? 64 : 204, wet * 2); B = mix(B, dark ? 86 : 226, wet * 2); } }
      else { R = mix(132, 92, e * 1.7) * shade; Gc = mix(168, 128, e * 1.7) * shade; B = mix(84, 78, e * 1.7) * shade; if (e > 0.5) { R = mix(R, 58, (e - 0.5) * 6); Gc = mix(Gc, 96, (e - 0.5) * 6); B = mix(B, 70, (e - 0.5) * 6); }
        if (wet) { R = mix(R, 62, wet * 2); Gc = mix(Gc, 138, wet * 2); B = mix(B, 152, wet * 2); } }
      d[i * 4] = R; d[i * 4 + 1] = Gc; d[i * 4 + 2] = B; d[i * 4 + 3] = 255;
    }
    c.putImageData(img, 0, 0);
    if (!plain) {                                   // a patchwork of fields on the low ground, woods on the high ground
      const cell = 16, crops = ["rgba(228,198,96,.42)", "rgba(228,198,96,.42)", "rgba(242,216,58,.46)", "rgba(152,106,74,.4)", "rgba(112,164,78,.4)"];
      for (let y = 0; y < H; y += cell) for (let x = 0; x < W; x += cell) {
        const e = hgt[Math.min(H - 1, y + 8) * W + Math.min(W - 1, x + 8)], pick = r();
        if (e > 0.4 || Math.abs(y + 8 - river(x + 8)) < 14 || pick < 0.5) continue;
        c.fillStyle = crops[Math.floor(r() * crops.length)];
        c.fillRect(x + 1, y + 1, cell * (r() > 0.8 ? 2 : 1) - 2, cell - 2);
      }
      c.fillStyle = "rgba(44,88,56,.55)";
      for (let k = 0; k < 900; k++) { const x = Math.floor(r() * W), y = Math.floor(r() * H); if (hgt[y * W + x] > 0.46) { c.beginPath(); c.arc(x, y, 2.2 + r() * 2, 0, 7); c.fill(); } }
    }
    const towns = [[0.22, 0.30, 15, "Hollowbrook"], [0.66, 0.66, 21, "Millford"], [0.84, 0.20, 11, "Ashby"], [0.40, 0.84, 8, ""], [0.10, 0.72, 7, ""]];
    towns.forEach(([u, v, s]) => {
      for (let k = 0; k < s * 6; k++) {
        const a = r() * 6.28, q = Math.pow(r(), 0.8) * s * 1.9;
        c.fillStyle = plain ? (dark ? "rgba(255,255,255,.20)" : "rgba(20,26,36,.22)") : r() > 0.45 ? "#efe6d6" : "#c0603f";
        c.fillRect(Math.round(u * W + Math.cos(a) * q), Math.round(v * H + Math.sin(a) * q * 0.8), 3, 3);
      }
    });
    const routes = [[1, [[0.22, 0.30], [0.42, 0.40], [0.66, 0.66], [0.80, 0.44], [0.84, 0.20]]], [12, [[0.50, 0.08], [0.56, 0.36], [0.66, 0.66]]], [2, [[0.66, 0.66], [0.40, 0.84], [0.22, 0.56], [0.22, 0.30]]],
      [3, [[0.22, 0.30], [0.50, 0.20], [0.84, 0.20]]], [4, [[0.40, 0.84], [0.12, 0.72]]], [6, [[0.94, 0.86], [0.80, 0.78], [0.66, 0.66]]], [7, [[0.40, 0.84], [0.56, 0.80], [0.66, 0.66]]], [5, [[0.84, 0.20], [0.94, 0.36]]]];
    if (mode !== "owner") routes.forEach(([colour, pts], idx) => {
      const line = G.lines[idx], wide = mode === "cargo" ? 1.5 + (line ? line.load / 16 : 3) : mode === "lines" ? 5 : 3.2;
      const path = () => { c.beginPath(); c.moveTo(pts[0][0] * W, pts[0][1] * H);
        for (let i = 1; i < pts.length - 1; i++) { const mx = (pts[i][0] + pts[i + 1][0]) / 2, my = (pts[i][1] + pts[i + 1][1]) / 2; c.quadraticCurveTo(pts[i][0] * W, pts[i][1] * H, mx * W, my * H); }
        const l = pts[pts.length - 1]; c.lineTo(l[0] * W, l[1] * H); };
      c.lineJoin = c.lineCap = "round";
      path(); c.strokeStyle = dark || !plain ? "rgba(8,10,14,.62)" : "rgba(255,255,255,.95)"; c.lineWidth = wide + 3; c.stroke();
      path(); c.strokeStyle = col(colour); c.lineWidth = wide; c.stroke();
    });
    if (mode === "owner") { [[1, 0, 70], [1, 1, 84], [2, 2, 60], [6, 3, 48]].forEach(([colour, t, rad]) => { c.fillStyle = col(colour); c.globalAlpha = 0.42; c.beginPath(); c.arc(towns[t][0] * W, towns[t][1] * H, rad, 0, 7); c.fill(); }); c.globalAlpha = 1; }
    c.font = "600 19px Barlow, sans-serif"; c.textBaseline = "middle";
    towns.forEach(([u, v, s, name]) => {
      c.beginPath(); c.arc(u * W, v * H, 5, 0, 7); c.fillStyle = "#fff"; c.fill(); c.lineWidth = 2.5; c.strokeStyle = "#12151b"; c.stroke();
      if (name) { c.lineWidth = 4; c.strokeStyle = plain && !dark ? "rgba(255,255,255,.9)" : "rgba(8,10,14,.75)"; c.fillStyle = plain && !dark ? "#12151b" : "#fff"; c.strokeText(name, u * W + 11, v * H - 13); c.fillText(name, u * W + 11, v * H - 13); }
    });
  }

  /* ---------------- World labels and the callout ---------------- */
  function worldPos(u, v) {
    const vw = Math.max(Stage.w, (Stage.h * 16) / 9), vh = (vw * 9) / 16;
    return { x: (Stage.w - vw) / 2 + u * vw, y: (Stage.h - vh) / 2 + v * vh };
  }
  function WorldLayer() {
    const layer = h("#worldui");
    const items = [];
    G.labels.forEach(l => {
      const line = l.code && G.line(l.code);
      const el = h("button.wlabel", { type: "button", cls: "k-" + l.kind, tip: { t: l.tip + ": " + l.text, d: "Click to open. Right-click for more." } },
        line ? Code(line) : icon(l.icon, "s14"), l.text, l.n && h("span.n", { cls: l.warn ? "warn" : "" }, l.n));
      el.addEventListener("click", e => { sfx("ui.press"); if (Game.whyMode) { setWhyMode(false); window.Screens.why(l.open[0] === "vehicle" ? "vehicle:" + l.open[1] : l.open[0], { anchor: el }); } else WM.open(l.open[0], l.open[1]); });
      el.addEventListener("contextmenu", e => { e.preventDefault(); e.stopPropagation(); const p = Stage.pt(e);
        Menu.open([{ head: l.text }, { icon: "expand", label: "Open", on: () => WM.open(l.open[0], l.open[1]) }, { icon: "pin", label: "Open and pin", on: () => WM.open(l.open[0], l.open[1], { pinned: true }) }, { icon: "follow", label: "Go there", key: "Z" }, "-", { icon: "why", label: "Why?", key: "F1", on: () => window.Screens.why(l.open[0] === "vehicle" ? "vehicle:" + l.open[1] : l.open[0], { anchor: el }) }], p); });
      items.push([el, l.u, l.v]); layer.append(el);
      /* A vehicle's tag is up only while it is selected (its window or its live view is open) or under the pointer;
         in this still picture there is nothing to point at, so: while selected. */
      if (l.kind === "vehicle") setInterval(() => el.classList.toggle("sel", WM.list.some(w => (w.kind === "vehicle" || w.kind === "liveview") && w.key === l.open[1])), 150);
    });
    if (G.callout) {
      const co = h("button.callout.pane", { type: "button", tip: { t: "Why?", d: "Click for the cause and a fix." } }, icon("why"), G.callout.text);
      co.addEventListener("click", () => { sfx("why.open"); window.Screens.why(G.callout.why, { anchor: co }); });
      items.push([co, G.callout.u, G.callout.v, true]); layer.append(co);
    }
    const place = () => items.forEach(([el, u, v, callout]) => {
      const p = worldPos(u, v);
      if (callout) { el.style.left = Math.round(p.x - 16) + "px"; el.style.top = Math.round(p.y - 24 - 30) + "px"; }
      else { el.style.left = Math.round(p.x) + "px"; el.style.top = Math.round(p.y) + "px"; }
    });
    Stage.onFit(place); setTimeout(place);
    return layer;
  }

  /* ---------------- Assemble ---------------- */
  function build() {
    const world = document.querySelector("#world .view");
    world.style.backgroundImage = "url(" + G.world + ")";
    const fitWorld = () => { const w = Math.max(Stage.vw(), (Stage.vh() * 16) / 9); world.style.width = w + "px"; world.style.height = (w * 9) / 16 + "px"; };
    Stage.onFit(fitWorld); fitWorld();
    add(Stage.el, WorldLayer(), TopBar(), MiniMap(), ToolOptions(), BuildBar(), h("#toasts"), h("#snack"), h("#sfxlog.pane-over"));
    worldDrag(document.getElementById("world"));

    TOOLS.forEach(t => Keys.on(t.key, t.name, () => setTool(Game.tool === t.id ? null : t.id), "Build"));
    OPT_KEYS.forEach((k, i) => Keys.on(k, "Tool option " + (i + 1), () => { const t = TOOLS.find(x => x.id === Game.tool); if (t && t.options[i]) setTool(t.id, i); }, "Build"));
    PANELS.forEach(p => Keys.on(p.key, p.name, p.open, "Windows"));
    Keys.on("Space", "Pause or resume", () => setSpeed(Game.speed ? 0 : (Game.lastSpeed || 1)), "Time");
    Keys.on("=", "Faster", () => setSpeed(Math.min(3, Game.speed + 1)), "Time");
    Keys.on("+", "Faster", () => setSpeed(Math.min(3, Game.speed + 1)), "Time");
    Keys.on("-", "Slower", () => setSpeed(Math.max(0, Game.speed - 1)), "Time");
    Keys.on("ctrl+z", "Undo", undo, "Build");
    Keys.on("ctrl+y", "Redo", redo, "Build");
    Keys.on("ctrl+shift+z", "Redo", redo, "Build");
    Keys.on("F1", "Why? mode", () => setWhyMode(!Game.whyMode), "General");
    Keys.on("m", "Full map", () => window.Screens.diagram(), "Windows");
    Keys.on("p", "Postcard mode", () => window.Screens.postcard(), "General");
    if (!CAPTURE) setInterval(() => { if (Game.speed) for (let i = 0; i < [0, 1, 3, 9][Game.speed]; i++) tick(); }, 900);
  }
  window.HUD = { build, setTool, setSpeed, money, undo, redo, TOOLS, PANELS, built, showCost, setWhyMode, worldPos, drawMap };
})();
