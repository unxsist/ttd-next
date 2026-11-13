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

  /* ---------------- Main menu ---------------- */
  Screens.menu = function () {
    const m = Modal.open({ bare: true, body: h(".mainmenu.pane",
      h(".brand", icon("logo"), h(".col", h("span.wordmark", "Waybill"), h("span.caption", "Working title"))),
      h(".tagline", "A living model railway you run as a business, from 1850 to 2050."),
      BigList([
        { label: "Continue", sub: G.company.name + " · " + fmt.date(G.date) + " · " + fmt.compact(G.company.balance), key: "Enter", primary: true, thumb: G.world, on: () => m.close() },
        { label: "New game", key: "N", on: () => { close(); document.body.classList.add("in-menu"); Screens.newgame(); } },
        { label: "Load game", sub: "12 saved games", key: "L" },
        { label: "Multiplayer", sub: "Comes later", disabled: true },
        { label: "Postcards", sub: "Your album: 34 pictures", key: "P" },
        "-",
        { label: "Settings", key: "S", on: () => Screens.settings() },
        { label: "Quit to desktop", key: "Q" },
      ]),
      h(".grow"), h(".caption.ver", "Interface prototype · not the game")) });
    m.el.classList.add("screen-left");
    document.body.classList.add("in-menu");       // no game is running behind the main menu: the HUD is gone
    const close = m.close; m.close = () => { document.body.classList.remove("in-menu"); close(); };
    return m;
  };

  /* ---------------- New game ---------------- */
  Screens.newgame = function () {
    let tier = "cozy";
    const facts = { // the plan section 7
      sandbox: ["Unlimited", "None", "Off", "Off", "Always friendly", "Full"], cozy: ["Generous, no interest", "None", "Off", "Off", "Forgiving", "Full"],
      easy: ["Comfortable", "Bailout", "Off", "Passive", "Forgiving", "Full, short window"], medium: ["Standard", "Yes, slow", "Rare", "Competitive", "Normal", "Partial"],
      hard: ["Tight", "Yes", "Normal", "Aggressive", "Strict", "Small"], godlike: ["Brutal", "Yes, fast", "Frequent", "Ruthless", "Hostile", "None"],
    };
    const factBox = h("dl.kv.facts"), tiers = h(".tiers");
    const draw = () => {
      clear(tiers); add(tiers, TIERS.map(t => [t.sep && h(".sep-h", { style: "margin:4px 0" }), (() => {
        const b = h("button.tier", { type: "button", cls: t.id === tier ? "is-on" : "" }, h("span.radio"), h(".col.grow", h("span.t", t.name), h("span.caption", t.text)));
        b.addEventListener("click", () => { tier = t.id; sfx("ui.toggle.on"); draw(); });
        return b; })()]));
      clear(factBox); add(factBox, ["Money", "Bankruptcy", "Breakdowns", "Rival companies", "Town councils", "Undo refund"].map((k, i) => [h("dt", k), h("dd", facts[tier][i])]));
    };
    draw();
    const yearVal = h("span.strong.num", { style: "width:40px" }, "1905"), lenVal = h("span.strong.num", { style: "width:52px" }, "20 min");
    const m = Modal.open({ title: "New game", iconName: "plus", width: 860, cls: "newgame",
      body: h(".two-col",
        h(".col", h(".sect", h(".sect-head", "Your company"), h(".row", h("label.field.grow", icon("edit"), h("input", { value: "Hollowbrook & Western" })), h("button.swatch", { type: "button", style: { "--c": "var(--ln-1)" }, tip: "Company colour" }))),
          h(".sect.flush", h(".sect-head", "The world"),
            Row("Map size", "Larger maps take longer to fill.", Seg([{ id: 0, label: "256" }, { id: 1, label: "512" }, { id: 2, label: "1024" }, { id: 3, label: "2048" }], 1, null, "quiet")),
            Row("Landscape", null, sel(["Rolling river valleys", "Flat lowlands and lakes", "Hills and moors", "Mountains and passes"], null, 200)),
            Row("Starting year", "Vehicles, buildings and music follow the year.", h(".row", { style: "width:200px" }, Slider({ min: 1850, max: 2040, step: 5, value: 1905, onInput: v => (yearVal.textContent = v) }), yearVal)),
            Row("Towns", null, Seg([{ id: 0, label: "Few" }, { id: 1, label: "Normal" }, { id: 2, label: "Many" }], 1, null, "quiet")),
            Row("Industries", null, Seg([{ id: 0, label: "Few" }, { id: 1, label: "Normal" }, { id: 2, label: "Many" }], 1, null, "quiet")),
            Row("Length of a year", "How long a game year lasts at normal speed.", h(".row", { style: "width:200px" }, Slider({ min: 10, max: 60, step: 5, value: 20, onInput: v => (lenVal.textContent = v + " min") }), lenVal)),
            Row("Seed", "The same seed makes the same world.", h(".row", h("label.field", { style: "width:136px" }, h("input", { value: "HOLLOW-1905" })), IBtn("replace", { tip: "Roll a new seed" }))))),
        h(".col", h(".sect", h(".sect-head", "How hard", h("span.more", "You can change this later, except Godlike")), tiers), h(".sect", h(".sect-head", "What that means"), factBox))),
      onClose: () => document.body.classList.remove("in-menu"),
      foot: [Btn("Back", { cls: "ghost", key: "Esc", on: () => { m.close(); Screens.menu(); } }), h(".spacer"), h("span.caption", "Making the world takes about ten seconds."), Btn("Start", { cls: "primary lg", key: "Enter", on: () => m.close() })] });
    if (q.get("screen") === "newgame") document.body.classList.add("in-menu");
    return m;
  };

  /* ---------------- Settings ---------------- */
  Screens.settings = function (startTab) {
    let tab = startTab || "interface";
    const scaleVal = h("span.strong.num", { style: "width:44px" }, Stage.user + "%");
    const vol = (v) => { const out = h("span.strong.num", { style: "width:40px" }, v + "%"); return h(".row", { style: "width:220px" }, Slider({ value: v, onInput: x => (out.textContent = x + "%") }), out); };
    const pages = {
      interface: () => [
        Row("Theme", "Both themes are the same interface in different colours.", Seg([{ id: "dark", label: "Dark" }, { id: "light", label: "Light" }], Theme.get(), t => Theme.set(t))),
        Row("Interface size", "From 75% to 150%. 100% is tuned for a 1440p monitor.", h(".row", { style: "width:220px" }, Slider({ min: 75, max: 150, step: 5, value: Stage.user, ticks: 3, onInput: v => { scaleVal.textContent = v + "%"; Stage.setUser(v); } }), scaleVal)),
        Row("Blur behind panels", "Turn off on slower graphics cards. Panels become solid.", Switch(!document.documentElement.classList.contains("no-blur"), on => document.documentElement.classList.toggle("no-blur", !on))),
        Row("Hotkeys on buttons", "Show the key in the corner of each tool.", Switch(true, on => document.body.classList.toggle("no-keys", !on))),
        Row("Tooltips", null, sel(["After a short pause", "At once", "Only while holding Alt"])),
        Row("Line patterns", "Add dashes and dots to line colours on the map and in the diagram.", Switch(false)),
        Row("Numbers and dates", null, sel(["1,234.50 · 14 May 1905", "1.234,50 · 14 mei 1905", "1 234,50 · 14.05.1905"])),
        Row("Currency", null, sel(["Pound (£)", "Euro (€)", "Dollar ($)", "Follows the map"])),
      ],
      display: () => [
        Row("Resolution", null, sel(["2560 x 1440", "1920 x 1080", "3440 x 1440", "3840 x 2160"])),
        Row("Window", null, Seg([{ id: 0, label: "Full screen" }, { id: 1, label: "Borderless" }, { id: 2, label: "Window" }], 1, null, "quiet")),
        Row("Picture quality", null, sel(["High", "Medium", "Low", "Custom"])),
        Row("Tilt-shift", "The miniature blur at the top and bottom of the view.", vol(60)),
        Row("Frame rate limit", null, sel(["Match the monitor", "60", "120", "No limit"])),
        Row("Extra live views", "How many pinned live views may update at once.", sel(["4", "2", "8"])),
      ],
      sound: () => [Row("Everything", null, vol(80)), Row("Music", "Jazz that follows the year.", vol(70)), Row("World", "Trains, towns, weather of the season.", vol(85)), Row("Interface", null, vol(50)), Row("Play sound when the game is in the background", null, Switch(false))],
      game: () => [
        Row("Save automatically", null, sel(["Every 5 minutes", "Every 15 minutes", "Every game year", "Never"])),
        Row("Pause when news arrives", "For important news only.", Switch(false)),
        Row("Ask before removing", "A confirmation for anything that costs more than a month of income.", Switch(true)),
        Row("Edge scrolling", "Move the view when the pointer touches the screen edge.", Switch(true)),
        Row("Language", null, sel(["English", "Nederlands", "Deutsch", "Français"])),
      ],
      keys: () => {
        const groups = {};
        Keys.list.forEach(k => (groups[k.group] = groups[k.group] || []).push(k));
        return Object.entries(groups).map(([g, list]) => [h(".keys-head", g), list.map(k => h(".set-row.key-row", h("span.grow", k.label), h("button.keycap", { type: "button", tip: { t: "Change key", d: "Click, then press the new key." } }, (k.combo === "+" ? ["+"] : k.combo.split("+")).map(s => h("span.key", s.length === 1 ? s.toUpperCase() : s[0].toUpperCase() + s.slice(1))))))]);
      },
    };
    const page = h(".set-page");
    const show = () => { clear(page); add(page, pages[tab]()); page.scrollTop = 0; };
    const nav = h(".set-nav", [["interface", "Interface", "eye"], ["display", "Display", "monitor"], ["sound", "Sound", "sound"], ["game", "Game", "settings"], ["keys", "Keys", "keyboard"]].map(([id, label, ic]) => {
      const b = h("button.big-item", { type: "button", cls: id === tab ? "is-on" : "" }, icon(ic), h("span.t.grow", label));
      b.addEventListener("click", () => { tab = id; [...nav.children].forEach(c => c.classList.toggle("is-on", c === b)); sfx("ui.tab"); show(); });
      return b;
    }));
    show();
    const m = Modal.open({ title: "Settings", iconName: "settings", width: 720, cls: "settings", body: h(".set-grid", nav, page),
      foot: [Btn("Restore defaults", { cls: "ghost", icon: "undo" }), h(".spacer"), h("span.caption", "Changes apply at once."), Btn("Done", { cls: "primary", key: "Esc", on: () => m.close() })] });
    return m;
  };

  /* ---------------- Pause menu ---------------- */
  Screens.pause = function () {
    const was = Game.speed; HUD.setSpeed(0);
    const m = Modal.open({ title: "Paused", iconName: "pause", width: 300, cls: "pausemenu", onClose: () => HUD.setSpeed(was || 1),
      body: BigList([
        { label: "Resume", key: "Esc", primary: true, on: () => m.close() },
        { label: "Save game", sub: "Last saved 3 minutes ago", key: "F5", on: () => { m.close(); Snack.show({ iconName: "save", text: "Game saved", ms: 2500 }); } },
        { label: "Load game", key: "F9" },
        { label: "Settings", key: "S", on: () => Screens.settings() },
        "-",
        { label: "Main menu", on: () => { m.close(); Screens.menu(); } },
        { label: "Quit to desktop" },
      ]) });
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
