/* The contextual windows. Each WM.register() is one engine window class; `build` receives the thing's key
   and returns the title, an optional live view and tabs, the body and the footer. */
(function () {
  "use strict";
  const { h, add, clear, icon, fmt, sfx, Stage, Btn, IBtn, Switch, Check, Seg, Slider, Select, Bar, Pill, Code, Spark, svg, roll, Tabs, TabView, Table, Menu, Pop, Toast, Snack, Modal, WM, CAPTURE } = UI;
  const Screens = (window.Screens = window.Screens || {});
  const STATE = { running: ["running", "pos"], loading: ["loading", "t2"], waiting: ["waiting", "warn"], broken: ["broken", "neg"], lost: ["lost", "neg"] };
  const stateIcon = s => icon(STATE[s][0], STATE[s][1]);
  const openLine = id => WM.open("line", id);
  const kv = pairs => h("dl.kv", pairs.map(([k, v, cls]) => [h("dt", k), h("dd", { cls }, v)]));
  const kv2 = pairs => h(".kv.two", pairs.map(([k, v, cls]) => [h("span.k", k), h("span.v", { cls }, v)]));

  /* ---------------- Live view ---------------- */
  function LiveView(v, opts = {}) {
    const img = h(".img");
    if (v.live.img) img.style.backgroundImage = "url(" + v.live.img + ")";
    else {
      const z = v.live.zoom, W = opts.w || 378, H = opts.h || 178;
      Object.assign(img.style, { backgroundImage: "url(" + G.world + ")", backgroundSize: 2560 * z + "px " + 1440 * z + "px",
        backgroundPosition: Math.round(W / 2 + 10 - v.live.u * 2560 * z) + "px " + Math.round(H / 2 + 10 - v.live.v * 1440 * z) + "px" });
    }
    let following = !!opts.following;
    const follow = IBtn("follow", { cls: "sm" + (following ? " is-on" : ""), tip: { t: "Follow", k: "C", d: "Keep the main camera on this vehicle." }, on: (e, b) => { following = !following; b.classList.toggle("is-on", following); sfx("vehicle.follow"); } });
    return h(".live", img,
      h(".tools", follow, opts.pinnable && IBtn("expand", { cls: "sm", tip: { t: "Pin this view", d: "Open the live view as its own small window that stays on screen." }, on: () => WM.open("liveview", v.id, { pinned: true }) })),
      h(".chips", h("span.chip", { cls: STATE[v.state][1] === "t2" ? "" : STATE[v.state][1] }, icon(STATE[v.state][0]), v.stateText), v.speed > 0 && h("span.chip", v.speed + " " + G.unit.speed)));
  }

  function Consist(v) {
    return h(".consist", v.consist.map((c, i) => {
      if (c.t !== "car") return h(".car", { cls: c.t + (i > 0 && c.t === "loco" ? " rear" : ""), style: { "--w": c.w + "px" }, tip: c.name });
      return h(".car", { style: { "--v": (c.load / c.cap) * 100 + "%" }, tip: { t: c.name, d: c.load + " of " + c.cap + " " + v.unit } }, h("i"));
    }));
  }
  function Route(line, v) {
    const n = line.stops.length - 1, pos = v ? ((v.leg + v.legPos) / n) * 100 : null;
    return h(".route", { style: { "--c": "var(--ln-" + line.colour + ")" } },
      h(".track", line.stops.map((s, i) => h("i.stop", { style: { left: (i / n) * 100 + "%" } })), pos != null && h("b.train", { style: { left: pos + "%" }, tip: v.name })),
      h(".names", line.stops.map((s, i) => h("span", { cls: v && i === v.leg + 1 ? "next" : "" }, G.places[s]))));
  }

  /* ---------------- Vehicle ---------------- */
  WM.register("vehicle", {
    width: 380,
    at: (me, S) => ({ x: S.w - me.w - 8, y: S.h - me.h - 64 > 380 ? 380 : 44 }),
    build(id, win, opts) {
      const v = G.vehicles[id], line = G.line(v.line);
      const overview = () => [
        h(".sect", h(".status", stateIcon(v.state), h("span.what", v.stateText), h("span.eta", v.eta)), Consist(v),
          h(".row", { style: "margin-top:4px" }, h("span.label", "Load"), Bar((v.load / v.cap) * 100, "tall"), h("span.strong", fmt.int(v.load) + " / " + fmt.int(v.cap)), h("span.t2", v.unit))),
        h(".sect", kv2([
          ["Speed", v.speed + " " + G.unit.speed], ["Top speed", v.maxSpeed + " " + G.unit.speed],
          ["Income this year", fmt.money(v.income, true), "pos"], ["Running costs", fmt.money(-v.costs), ""],
          ["Profit last year", fmt.money(v.profitLast, true), fmt.signCls(v.profitLast)], ["Reliability", fmt.pct(v.reliability)],
          ["Model", v.model], ["Age", v.age + " of " + v.life + " years"]])),
        h(".sect", h(".sect-head", "Route", h("span.more", "every " + line.headway + " days")), Route(line, v)),
      ];
      const orders = () => [
        h(".sect", h(".t2", { style: "font-size:var(--fs-small);line-height:17px" }, "This train follows ", Pill(line, () => openLine(line.id)), ". Change the line and every train on it follows.")),
        h(".list.orders", { style: { "--c": "var(--ln-" + line.colour + ")" } }, line.stops.map((s, i) => h(".list-row", { cls: i === v.leg + 1 ? "is-on" : "" }, h("span.n", i + 1), h("span.name", G.places[s]),
          h("span.rule", i === 0 ? "Wait until full, at most 10 days" : "Load what is there and go")))),
        h(".sect", h(".row", Check(false), h("span", "Give this train its own orders"), h("span.badge.quiet", "Expert"))),
      ];
      const cargo = () => [
        h(".sect", h(".sect-head", "On board", h("span.more", fmt.int(v.load) + " of " + fmt.int(v.cap) + " " + v.unit)),
          h(".list", v.cargo.map(c => h(".list-row", { style: "padding:0" }, icon(c.cargo), h("span.name", fmt.int(c.amount)), h("span.t2", "for " + c.to), h(".grow"), Bar((c.amount / v.cap) * 100))))),
        h(".sect", h(".sect-head", "By vehicle"), v.consist.filter(c => c.t === "car" || c.load).map(c => h(".row", { style: "height:22px;font-size:var(--fs-small)" }, h("span.t2", { style: "width:110px" }, c.name), Bar(((c.load || 0) / (c.cap || 95)) * 100), h("span.num", { style: "width:52px" }, (c.load || 0) + " / " + (c.cap || 95))))),
      ];
      const history = () => {
        const max = Math.max(...v.history.map(y => Math.abs(y.profit)));
        return [
          h(".sect", h(".sect-head", "Profit by year"), h(".yearbars", v.history.map(y => h(".yb", { cls: (y.profit < 0 ? "neg " : "") + (y.partial ? "partial" : "") }, h("b", fmt.compact(y.profit, true)), h("i", { style: { height: (Math.abs(y.profit) / max) * 32 + "px" } }), h("span", y.y + (y.partial ? " so far" : "")))))),
          h(".list.log", v.log.map(([d, t]) => h(".list-row", h("span.when", d), h("span", t)))),
        ];
      };
      const tabs = TabView([{ id: "overview", label: "Overview", build: overview }, { id: "orders", label: "Orders", build: orders }, { id: "cargo", label: "Cargo", build: cargo }, { id: "history", label: "History", build: history }], opts.tab || "overview");
      return {
        title: v.name, icon: v.kind, pill: Pill(line, () => openLine(line.id)),
        why: b => Screens.why("vehicle:" + id, { anchor: b }),
        top: LiveView(v, { pinnable: true, following: true }), tabs,
        foot: [
          Btn("Send to depot", { icon: "depot", tip: { t: "Send to depot", k: "D", d: "It finishes its run, then goes for service. Sell or replace it there." }, on: () => { sfx("vehicle.depot"); Snack.show({ iconName: "depot", text: v.name + " will go to Millford depot", action: { label: "Undo", key: "Ctrl+Z", on: () => {} } }); } }),
          Btn("Replace", { icon: "replace", tip: { t: "Replace", d: "Swap for a newer model next time it is serviced." }, on: () => WM.open("catalogue") }),
          h(".spacer"),
          IBtn("more", { tip: "More", on: (e, b) => Menu.open([{ icon: "clone", label: "Buy another like this", key: "Ctrl+D" }, { icon: "edit", label: "Rename", key: "F2" }, { icon: "replace", label: "Turn around" }, "-", { icon: "trash", label: "Sell", danger: true, disabled: true }], { anchor: b }) }),
        ],
      };
    },
  });

  /* ---------------- Pinned live view: just the camera, small ---------------- */
  WM.register("liveview", {
    width: 264, multi: true,
    at: (me, S) => ({ x: 8, y: S.h - 236 - 16 - me.h - 4 }),
    build(id) {
      const v = G.vehicles[id], line = G.line(v.line);
      const body = h(".col", LiveView(v, { w: 262, h: 146 }));
      const r = { title: v.name, icon: v.kind, pill: Code(line), why: b => Screens.why("vehicle:" + id, { anchor: b }), body };
      setTimeout(() => body.closest(".win").classList.add("liveonly"));
      body.addEventListener("dblclick", () => WM.open("vehicle", id));
      return r;
    },
  });

  /* ---------------- Lines: the manager ---------------- */
  WM.register("lines", {
    width: 468,
    at: () => ({ x: 8, y: 44 }),
    build() {
      let mode = "all", text = "";
      const rows = () => G.lines.filter(l => (mode === "all" || l.mode === mode) && l.name.toLowerCase().includes(text));
      const holder = h(".col");
      const draw = () => {
        const list = rows();
        clear(holder).append(Table({
          rows: list, sort: { col: "profit", dir: "desc" },
          cols: [
            { id: "name", label: "Line", get: l => l.name, cell: l => h(".cell-line", Code(l), h("span.ell", { style: "font-size:var(--fs-body);font-weight:500" }, l.name), icon(l.cargo, "s14")) },
            { id: "veh", label: "Vehicles", num: true, w: 58, get: l => l.vehicles },
            { id: "load", label: "Load", num: true, w: 72, get: l => l.load, cell: l => h(".cell-load", Bar(l.load, l.load < 50 ? "warn" : ""), h("span", fmt.pct(l.load))), tip: { t: "Load", d: "How full the vehicles are on average when they leave a stop." } },
            { id: "profit", label: "Profit", num: true, w: 74, tip: { t: "Profit", d: "Income minus running costs, this year so far." }, get: l => l.profit, cell: l => h("span", { cls: fmt.signCls(l.profit) }, fmt.compact(l.profit, true)) },
            { id: "trend", label: "12 months", w: 72, num: true, sort: false, cell: l => Spark(l.trend, { cls: l.profit < 0 ? "neg" : "", zero: true }) },
            { id: "flag", label: "", w: 28, sort: false, cls: "c-icon", cell: l => l.issue ? h("i.i.i-warning.flag", { tip: { t: "Needs attention", d: l.issue } }) : null },
          ],
          onRow: l => openLine(l.id),
          selected: l => WM.list.some(w => w.kind === "line" && w.key === l.id),
          onMenu: (l, e) => Menu.open([{ head: l.name }, { icon: "edit", label: "Edit line", on: () => openLine(l.id) }, { icon: "plus", label: "Add a vehicle", on: () => WM.open("catalogue") }, { icon: "eye", label: "Show on the map" },
            { icon: "clone", label: "Copy as a new line" }, "-", { icon: "trash", label: "Close this line", danger: true }], Stage.pt(e)),
          foot: [list.length + " lines", fmt.int(list.reduce((a, l) => a + l.vehicles, 0)), fmt.pct(list.reduce((a, l) => a + l.load, 0) / (list.length || 1)), h("span", { cls: "pos" }, fmt.compact(list.reduce((a, l) => a + l.profit, 0), true)), "", ""],
        }));
      };
      draw();
      const search = h("input", { placeholder: "Find a line", oninput: e => { text = e.target.value.toLowerCase(); draw(); } });
      return {
        title: "Lines", icon: "lines", sub: G.company.name,
        top: h(".winbar", h("label.field.grow", icon("search"), search), Seg([{ id: "all", label: "All" }, { id: "rail", label: "Rail" }, { id: "road", label: "Road" }], mode, m => { mode = m; draw(); }, "quiet"),
          Btn("New line", { cls: "primary", icon: "plus", tip: { t: "New line", k: "Ctrl+L", d: "Click the stops in order on the map. Vehicles are added afterwards." }, on: () => { sfx("line.create"); openLine("valley"); } })),
        body: holder,
      };
    },
  });
})();
