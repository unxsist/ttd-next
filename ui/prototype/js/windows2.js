/* More contextual windows: line editor, station, town, industry, the vehicle catalogue, finances, the Gazette,
   and the Why? inspector. */
(function () {
  "use strict";
  const { h, add, clear, icon, fmt, sfx, Stage, Btn, IBtn, Switch, Check, Seg, Slider, Select, Bar, Pill, Code, Spark, svg, roll, Tabs, TabView, Table, Menu, Pop, Toast, Snack, Modal, WM, CAPTURE } = UI;
  const Screens = (window.Screens = window.Screens || {});
  const STATE = { running: ["running", "pos"], loading: ["loading", "t2"], waiting: ["waiting", "warn"], broken: ["broken", "neg"], lost: ["lost", "neg"] };
  const kv2 = pairs => h(".kv.two", pairs.map(([k, v, cls]) => [h("span.k", k), h("span.v", { cls }, v)]));
  const RULES = ["Load what is there and go", "Wait until full", "Wait until full, at most 10 days", "Unload only", "Pass without stopping"].map((label, id) => ({ id, label }));
  const cargoName = c => ({ passengers: "Passengers", mail: "Mail", coal: "Coal", grain: "Grain", flour: "Flour", food: "Food", goods: "Goods", livestock: "Livestock", timber: "Timber", iron_ore: "Iron ore", steel: "Steel" })[c] || c;
  const Notice = (text, onWhy) => h(".notice", icon("warning"), h("span.grow", text), onWhy && Btn("Why?", { cls: "sm", icon: "why", on: (e, b) => onWhy(b) }));
  const Fold = (title, badge, build, open) => {
    const body = h(".fold-body", { hidden: !open });
    const head = h("button.fold-head", { type: "button" }, icon("chevron_right", "s14"), h("span", title), badge && h("span.badge.quiet", badge));
    const el = h(".fold", { cls: open ? "is-open" : "" }, head, body);
    let built = false;
    const set = on => { if (on && !built) { add(body, build()); built = true; } body.hidden = !on; el.classList.toggle("is-open", on); };
    head.addEventListener("click", () => { set(body.hidden); sfx("ui.tab"); });
    set(!!open);
    return el;
  };

  /* ---------------- Why? inspector: one plain sentence, then the fix one click away ---------------- */
  Screens.why = function (what, at = {}) {
    const src = what.startsWith("vehicle:") ? G.vehicles[what.slice(8)] : G[what];
    if (!src || !src.why) return;
    const w = src.why;
    const body = [
      h(".pop-head", icon("why"), "Why?", h("span.t3", { style: "font-weight:500" }, src.name), IBtn("close", { cls: "sm", tip: { t: "Close", k: "Esc" }, on: () => Pop.close() })),
      h(".cause", w.cause), h(".detail", w.detail),
      h(".fixes", w.fixes.map((f, i) => {
        const b = h("button.btn.fix", { type: "button", cls: f.primary ? "primary" : "" }, icon(f.icon), f.label, f.cost && h("span.cost", f.cost), i === 0 && h("span.key", { style: f.cost ? "" : "margin-left:auto" }, "Enter"));
        b.addEventListener("click", () => {
          Pop.close(); sfx("why.fix");
          if (f.open) WM.open(f.open[0], f.open[1]);
          else Snack.show({ iconName: "check", cls: "pos", text: f.toast || f.label, detail: f.cost ? "−" + f.cost : "Done", action: { label: "Undo", key: "Ctrl+Z", on: () => {} } });
          if (f.cost) HUD.money(-parseInt(f.cost.replace(/[^0-9]/g, ""), 10));
        });
        return b;
      })),
    ];
    Pop.open(body, at.anchor ? { anchor: at.anchor } : { x: at.x || 600, y: at.y || 300 });
    sfx("why.open");
  };

  /* ---------------- Line editor: stops first, plain loading rules, vehicles, expert orders folded away ---------------- */
  WM.register("line", {
    width: 420,
    at: (me, S) => ({ x: 8 + 468 + 4, y: 44 }),
    build(id, win) {
      const l = G.line(id), c = "var(--ln-" + l.colour + ")";
      const vehicles = G.lineVehicles[id] || G.lineVehicles.valley.slice(0, l.vehicles).map((v, i) => [(l.mode === "road" ? "Bus No. " : "Train No. ") + (i + 11), v[1], v[2].replace(/Ashby|Millford|Hollowbrook/, G.places[l.stops[i % l.stops.length]]), v[3], Math.round(l.profit / l.vehicles)]);
      const stops = h(".list.stops", { style: { "--c": c } }, l.stops.map((s, i) => h(".list-row",
        h("span.grip", { tip: "Drag to reorder" }, icon("grip", "s14")), h("span.n", i + 1), h("span.name.ell", G.places[s]), h(".grow"),
        Select(RULES, i === 0 && (id === "coal" || id === "valley") ? 2 : 0, () => sfx("line.change"), 222),
        IBtn("close", { cls: "sm", tip: "Remove this stop" }))));
      const vtable = Table({
        rows: vehicles, dense: true,
        cols: [
          { id: "n", label: "Vehicle", get: v => v[0], cell: v => h("span.strong", v[0]) },
          { id: "s", label: "Doing", w: 168, get: v => v[2], cell: v => h("span.state", icon(STATE[v[1]][0], STATE[v[1]][1]), h("span.ell", v[2])) },
          { id: "l", label: "Load", num: true, w: 46, get: v => v[3], cell: v => fmt.pct(v[3]) },
          { id: "p", label: "Profit", num: true, w: 66, get: v => v[4], cell: v => h("span", { cls: fmt.signCls(v[4]) }, fmt.compact(v[4], true)) },
        ],
        onRow: v => WM.open("vehicle", v[5] || "e3"),
      });
      const expert = () => h(".col.expert",
        [["Conditional orders", "Skip or repeat a stop when a condition holds, such as load below 50%.", false], ["Timetable", "Hold trains to fixed departure times and keep them evenly spaced.", false],
          ["Service at a depot", "Send trains for service every 150 days. Needed only when breakdowns are on.", true], ["Different loading rule per cargo", "For mixed trains: wait for coal, never wait for mail.", false]]
          .map(([t, d, on]) => h(".set-row", h(".col.grow", h("span.strong", t), h("span.caption", d)), Switch(on))));
      return {
        title: l.name, icon: l.kind || (l.mode === "road" ? "bus" : G.kindIcon), pill: Code(l), sub: cargoName(l.cargo) + " · " + (l.mode === "road" ? "road" : "rail"),
        why: l.issue ? b => Screens.why(id === "valley" ? "station" : "vehicle:g7", { anchor: b }) : null,
        body: [
          l.issue && Notice(l.issue, b => Screens.why(id === "valley" ? "station" : "vehicle:g7", { anchor: b })),
          h(".sect", kv2([["Vehicles", l.vehicles], ["Profit this year", fmt.money(l.profit, true), fmt.signCls(l.profit)], ["Average load", fmt.pct(l.load)], ["A vehicle every", l.headway + " days"]])),
          h(".sect.flush", h(".sect-head", "Stops", h("span.more", "Vehicles visit them in this order, then start again")), stops,
            h(".sect-foot", Btn("Add a stop", { icon: "plus", cls: "sm", tip: { t: "Add a stop", d: "Click a station on the map." } }), Btn("Reverse", { icon: "sort", cls: "sm ghost" }))),
          h(".sect.flush", h(".sect-head", "Vehicles on this line", h("span.more", vehicles.length)), vtable,
            h(".sect-foot", Btn("Add a vehicle", { icon: "plus", cls: "sm primary", tip: { t: "Add a vehicle", k: "Ins", d: "Buys the same model and consist as the others." }, on: () => WM.open("catalogue") }), Btn("Replace all", { icon: "replace", cls: "sm", on: () => WM.open("catalogue") }))),
          Fold("Expert orders", "Optional", expert, false),
        ],
        foot: [
          h("button.swatch", { type: "button", style: { "--c": c }, tip: { t: "Line colour", d: LINE_COLOURS[l.colour] }, onclick: e => colourMenu(e.currentTarget, l) }),
          Btn("Rename", { icon: "edit", cls: "ghost", key: "F2" }), Btn("Show on map", { icon: "eye", cls: "ghost" }), h(".spacer"), Btn("Close line", { icon: "trash", cls: "ghost danger", tip: { t: "Close this line", d: "Its vehicles go to the depot. You can undo this." } }),
        ],
      };
    },
  });
  function colourMenu(anchor, line) {
    const grid = h(".swatches", LINE_COLOURS.map((n, i) => i && h("button.swatch", { type: "button", cls: i === line.colour ? "is-on" : "", style: { "--c": "var(--ln-" + i + ")" }, tip: n,
      onclick: () => { line.colour = i; Pop.close(); sfx("line.change"); WM.list.filter(w => w.kind === "line" || w.kind === "lines").forEach(w => WM.fill(w, {})); } })));
    Pop.open([h(".pop-head", "Line colour"), grid, h(".detail", "Fourteen colours that stay apart for colour-blind players. A line is never told by colour alone: it also has a letter.")], { anchor, width: 236 });
  }

  /* ---------------- Station ---------------- */
  WM.register("station", {
    width: 380,
    at: (me, S) => ({ x: Math.round(S.w * 0.36), y: Math.round(S.h * 0.5) }),
    build() {
      const s = G.station;
      const cargo = h(".col", s.cargo.map((c, i) => {
        const diff = c.rating != null ? c.rating - c.was : 0;
        const causes = () => h(".causes", c.causes.map(([t, n]) => h(".cause-row", h("span", { cls: n > 0 ? "pos" : "neg" }, (n > 0 ? "+" : "−") + Math.abs(n) + "%"), h("span", t))));
        return h(".cargo-row", { cls: c.rating == null ? "is-off" : "" },
          h(".row", icon(c.cargo, "s20"), h("span.strong", { style: "width:86px" }, c.name), h("span.num", { style: "width:74px" }, c.rating == null ? "none" : fmt.int(c.waiting) + (c.unit ? " " + c.unit : "") ), h("span.t3", { style: "font-size:var(--fs-label)" }, c.rating == null ? "" : "waiting"), h(".grow"),
            c.rating != null ? [Bar(c.rating, c.rating < 50 ? "neg" : c.rating < 70 ? "warn" : "pos", c.was), h("span.strong.num", { style: "width:34px" }, fmt.pct(c.rating)), icon(diff < 0 ? "rating_down" : "rating_up", "s16 " + (diff < 0 ? "neg" : "pos"))] : h("span.caption", "No line carries this yet")),
          c.causes.length ? Fold("What moves this rating", null, causes, i === 0) : null);
      }));
      return {
        title: s.name, icon: "station", sub: "station · " + s.platforms + " platforms · built " + s.built,
        why: b => Screens.why("station", { anchor: b }),
        body: [
          Notice("Passengers are waiting too long: the rating fell from 78% to 64% this year.", b => Screens.why("station", { anchor: b })),
          h(".sect", h(".sect-head", "Waiting cargo and how people rate the service", h("span.more", "rating")), cargo),
          h(".sect", h(".sect-head", "Takes in"), h(".row.wrap", s.accepts.map(a => h("span.tag", icon(a, "s14"), cargoName(a))))),
          h(".sect", h(".sect-head", "Lines that call here"), h(".row.wrap", s.lines.map(id => Pill(G.line(id), () => WM.open("line", id))))),
        ],
        foot: [Btn("Rename", { icon: "edit", cls: "ghost", key: "F2" }), Btn("Show catchment", { icon: "eye", cls: "ghost", tip: { t: "Show catchment", d: "Highlight the houses and industries this station serves." } }), h(".spacer"), Btn("Go there", { icon: "follow", cls: "ghost", key: "Z" })],
      };
    },
  });

  /* ---------------- Town ---------------- */
  WM.register("town", {
    width: 380,
    at: (me, S) => ({ x: Math.round(S.w * 0.2), y: Math.round(S.h * 0.36) }),
    build() {
      const t = G.town;
      return {
        title: t.name, icon: "town", sub: "town · " + fmt.int(t.houses) + " buildings",
        why: b => Screens.why("town", { anchor: b }),
        body: [
          h(".sect", h(".figrow", h(".fig", h("span.label", "Population"), h("span.big", fmt.int(t.population)), h("span.pos", "+" + fmt.int(t.growth) + " this year")), Spark(t.history, { w: 132, hgt: 36, cls: "pos", area: true })),
            h(".row", { style: "margin-top:6px" }, icon("rating_up", "s16 pos"), h("span.strong", t.mood), h(".grow"), h("span.label", "Council"), Bar(t.opinion, "pos"), h("span.strong", fmt.pct(t.opinion)))),
          h(".sect.flush", h(".sect-head", "What the town wants"), h(".list", t.wants.map(w => h(".list-row.want", { cls: w.state },
            icon(w.cargo), h(".col.grow", h("span.name", w.name), h("span.caption", w.text)), w.state === "ok" ? icon("check", "pos") : Btn("Plan a line", { cls: "sm", icon: "lines" }))))),
          h(".sect", h(".sect-head", "The council asks"), h(".request", icon("flag", "acc"), h(".col.grow", h("span.strong", t.request.text), h("span.caption", "Reward " + fmt.money(t.request.reward) + ", " + t.request.due + ". No penalty if you decline.")),
            Btn("Take it on", { cls: "sm primary", on: () => { sfx("goal.done"); Snack.show({ iconName: "flag", cls: "acc", text: "Goal added", detail: t.request.text }); } }))),
        ],
        foot: [Btn("Fund new buildings", { icon: "home", cls: "ghost", tip: { t: "Fund new buildings", d: "Pay the council to build faster for a year.", x: "Cost|" + fmt.money(G.year > 2000 ? 800000 : 3000) } }), h(".spacer"), Btn("Go there", { icon: "follow", cls: "ghost", key: "Z" })],
      };
    },
  });

  /* ---------------- Industry ---------------- */
  WM.register("industry", {
    width: 380,
    at: (me, S) => ({ x: Math.round(S.w * 0.67), y: Math.round(S.h * 0.27) }),
    build() {
      const d = G.industry;
      const row = (c, right) => h(".io-row", icon(c.cargo, "s20"), h(".col.grow", h(".row", h("span.strong", c.name), h("span.t2", fmt.int(c.amount) + " " + c.unit + " a month")), right));
      return {
        title: d.name, icon: "industry", sub: d.type.toLowerCase() + " · since " + d.opened,
        why: b => Screens.why("industry", { anchor: b }),
        body: [
          Notice("48 t of flour a month is made here and nothing carries it away.", b => Screens.why("industry", { anchor: b })),
          h(".sect.chain", d.accepts.map(c => [h(".node", icon(c.cargo, "s20"), h("span.strong", c.name), h("span.caption", "by " + G.line("harvest").name)), icon("arrow_right", "s16")]),
            h(".node.here", icon(d.icon, "s24"), h("span.strong", d.type)), d.produces.map(c => [icon("arrow_right", "s16"), h(".node", icon(c.cargo, "s20"), h("span.strong", c.name), h("span.caption", c.amount + " " + c.unit + " a month"))]),
            icon("arrow_right", "s16"), h(".node.todo", icon("town", "s20"), h("span.strong", "Millford"), h("span.caption", "no line yet"))),
          h(".sect", h(".sect-head", "Takes in"), d.accepts.map(c => row(c, [h(".row", Bar((c.amount / c.want) * 100, "acc", 100), h("span.caption", "wants " + c.want + " " + c.unit)), h(".row", { style: "margin-top:2px" }, h("span.caption", "Brought by"), Pill(G.line("harvest"), () => WM.open("line", "harvest")))]))),
          h(".sect", h(".sect-head", "Makes"), d.produces.map(c => row(c, h(".row", Bar(c.carried, "neg"), h("span.caption.neg", c.carried + "% carried away"), h(".grow"), Btn("Plan a line", { cls: "sm primary", icon: "lines" }))))),
          h(".sect", h(".sect-head", "Production, last 12 months", h("span.more", "t of flour")), Spark(d.history, { w: 356, hgt: 44, area: true }), h(".caption", { style: "margin-top:6px;line-height:15px" }, d.note)),
        ],
        foot: [Btn("Show catchment", { icon: "eye", cls: "ghost" }), h(".spacer"), Btn("Go there", { icon: "follow", cls: "ghost", key: "Z" })],
      };
    },
  });

  /* ---------------- Buying vehicles: a catalogue with a comparison table ---------------- */
  WM.register("catalogue", {
    width: 760,
    at: (me, S) => ({ x: Math.round((S.w - me.w) / 2), y: Math.round(S.h * 0.16) }),
    build() {
      const list = G.catalogue, U = G.unit;
      let pick = list.find(v => v.isNew).id, tab = "main", forLine = G.lines[0].id;
      const thumb = (v, hgt) => h(".vthumb", { style: { height: hgt + "px", "background-image": "url(" + G.catalogueImg + ")", "background-position": "50% " + v.thumb * 50 + "%" } });
      const body = h(".col");
      const rowsDef = [
        ["Price", v => v.price, v => fmt.money(v.price), "low"],
        ["Top speed", v => v.speed, v => v.speed + " " + U.speed, "high"],
        ["Power", v => v.power, v => fmt.int(v.power) + " " + U.power, "high"],
        [G.year > 2000 ? "Carries" : "Pulls", v => v.pull, v => fmt.int(v.pull) + " " + (v.pullUnit || G.pullUnit), "high"],
        ["Running cost a year", v => v.running, v => fmt.money(v.running), "low"],
        ["Reliability", v => v.reliability, v => fmt.pct(v.reliability), "high"],
        ["Service life", v => v.life, v => v.life + " years", "high"],
        ["On sale since", v => v.since, v => v.since, null],
        ["You own", v => v.owned, v => v.owned || "none", null],
      ];
      const draw = () => {
        clear(body);
        if (tab !== "main") {
          return body.append(Table({ rows: G.wagons, cols: [
            { id: "n", label: "Vehicle", get: w => w[1], cell: w => h(".cell-line", icon(w[0], "s16"), h("span.strong", w[1])) },
            { id: "c", label: "Carries", w: 150, get: w => w[2] }, { id: "p", label: "Price", w: 110, num: true, get: w => w[3], cell: w => fmt.money(w[3]) },
            { id: "b", label: "", w: 96, sort: false, cell: () => Btn("Add to train", { cls: "sm", icon: "plus" }) }] }));
        }
        const cmp = h("table.table.compare");
        const best = (get, dir) => (dir ? (dir === "low" ? Math.min : Math.max)(...list.map(get)) : null);
        add(cmp, h("thead", h("tr", h("th", ""), list.map(v => h("th.vhead", { cls: v.id === pick ? "is-on" : "", onclick: () => { pick = v.id; sfx("ui.press"); draw(); } },
          thumb(v, 64), h(".row", h("span.vname", v.name), v.isNew && h("span.badge", "New")), h(".caption", v.role))))),
          h("tbody", rowsDef.map(([label, get, show, dir]) => {
            const b = best(get, dir), max = Math.max(...list.map(get));
            return h("tr", h("td.t2", label), list.map(v => h("td.num", { cls: (v.id === pick ? "is-on " : "") + (dir && get(v) === b ? "best" : "") },
              dir && h("span.cmpbar", { style: { "--v": (get(v) / max) * 100 + "%" } }), h("span", show(v)))));
          })),
          h("tfoot", h("tr", h("td", ""), list.map(v => h("td", { cls: v.id === pick ? "is-on" : "" }, Btn("Buy", { cls: v.id === pick ? "primary" : "", key: v.id === pick ? "Enter" : null, tip: { t: "Buy " + v.name, d: "It is delivered to the nearest depot of the line and starts work at once.", x: "Cost|" + fmt.money(v.price) },
            on: () => { sfx("vehicle.buy"); HUD.money(-v.price); Snack.show({ iconName: "check", cls: "pos", text: v.name + " bought for " + G.line(forLine).name, detail: fmt.money(-v.price, true), action: { label: "Undo", key: "Ctrl+Z", on: () => HUD.money(v.price) } }); } }))))));
        body.append(cmp);
      };
      draw();
      const tabs = Tabs([{ id: "main", label: G.catalogueTitle, count: list.length }, { id: "wagons", label: G.year > 2000 ? "Cars and pods" : "Coaches and wagons", count: G.wagons.length }, { id: "road", label: "Road vehicles", disabled: true }], tab, t => { tab = t; draw(); });
      return {
        title: "Buy a vehicle", icon: "vehicles", sub: fmt.date(G.date),
        top: h(".winbar.tabbed", tabs, h(".grow"), h("span.label", "For line"), Select(G.lines.map(l => ({ id: l.id, label: l.name })), forLine, v => (forLine = v), 150), h("label.field", { style: "width:150px" }, icon("search"), h("input", { placeholder: "Find a vehicle" }))),
        body,
        foot: [icon("info", "s16 t3"), h("span.caption", "Best value in each row is marked. Prices and running costs follow the difficulty you chose."), h(".spacer"), Btn("Replace old vehicles automatically", { cls: "ghost", icon: "replace" })],
      };
    },
  });

  /* ---------------- Finances: year by year, a graph, the loan ---------------- */
  WM.register("finances", {
    width: 640,
    at: (me, S) => ({ x: Math.round((S.w - me.w) / 2) - 180, y: Math.round(S.h * 0.14) }),
    build() {
      const f = G.finance, c = G.company, n = f.years.length;
      const sum = kind => f.years.map((_, i) => f.rows.filter(r => r[2] === kind).reduce((a, r) => a + r[1][i], 0));
      const inc = sum("in"), out = sum("out"), profit = inc.map((v, i) => v + out[i]);
      const cell = (v, cls) => h("td.num", { cls }, v === 0 ? h("span.t3", "–") : fmt.money(v));
      const line = (label, vals, cls, sign) => h("tr", { cls }, h("td", label), vals.map((v, i) => h("td.num", { cls: (i === n - 1 ? "now " : "") + (sign ? fmt.signCls(v) : "") }, v === 0 ? h("span.t3", "–") : fmt.money(v, sign))));
      const table = h("table.table.dense.fin", h("thead", h("tr", h("th", ""), f.years.map((y, i) => h("th.num", { cls: i === n - 1 ? "now" : "" }, y + (i === n - 1 ? " so far" : ""))))),
        h("tbody", f.rows.filter(r => r[2] === "in").map(r => line(r[0], r[1])), line("Income", inc, "subtotal"),
          f.rows.filter(r => r[2] === "out").map(r => line(r[0], r[1])), line("Costs", out, "subtotal"), line("Profit", profit, "total", true), line("Balance at year end", f.balance, "")));
      /* Chart: profit bars per year and the balance as a line. Data drawn by code. */
      const W = 618, H = 132, pad = 8, bw = (W - pad * 2) / n, top = 46, zero = 92, reach = 26;   // balance lane above, profit lane below
      const maxP = Math.max(...profit.map(Math.abs)), maxB = Math.max(...f.balance), cx = i => pad + i * bw + bw / 2;
      const text = (x, y, cls, s) => { const t = svg("text", { x, y, class: cls }); t.textContent = s; return t; };
      const bars = profit.map((p, i) => { const hh = Math.max(1, (Math.abs(p) / maxP) * reach); return svg("rect", { x: cx(i) - 22, y: p >= 0 ? zero - hh : zero, width: 44, height: hh, rx: 2, class: (p >= 0 ? "bar-pos" : "bar-neg") + (i === n - 1 ? " partial" : "") }); });
      const pts = f.balance.map((b, i) => [cx(i), 20 + (1 - b / maxB) * (top - 24)]);
      const chart = svg("svg", { class: "chart", width: W, height: H, viewBox: `0 0 ${W} ${H}` },
        svg("line", { x1: pad, x2: W - pad, y1: top + 8, y2: top + 8, class: "lane" }), svg("line", { x1: pad, x2: W - pad, y1: zero, y2: zero, class: "axis" }), bars,
        svg("path", { class: "balance", d: pts.map((p, i) => (i ? "L" : "M") + p[0] + " " + p[1]).join(" ") }), pts.map(p => svg("circle", { cx: p[0], cy: p[1], r: 2.5, class: "balance-dot" })),
        pts.map((p, i) => text(p[0], p[1] - 7, "val", fmt.compact(f.balance[i]))),
        f.years.map((y, i) => text(cx(i), H - 3, "tick", y + (i === n - 1 ? " so far" : ""))));
      let loan = c.loan;
      const step = c.maxLoan / 12, loanFig = h("span.big"), intFig = h("span.caption");
      const slider = Slider({ min: 0, max: c.maxLoan, step, value: loan, ticks: 12, onInput: v => setLoan(v) });
      function setLoan(v) {
        v = Math.max(0, Math.min(c.maxLoan, v)); const d = v - loan; loan = v; slider.set(v);
        roll(loanFig, v, fmt.money); intFig.textContent = "Interest " + c.interest + "% a year: " + fmt.money((v * c.interest) / 100) + ". Limit " + fmt.money(c.maxLoan) + ".";
        if (d) HUD.money(d);
      }
      setLoan(loan);
      return {
        title: "Finances", icon: "finances", sub: c.name + " · founded " + c.founded,
        body: [
          h(".sect.figs", h(".fig", h("span.label", "Balance"), h("span.big", fmt.money(Game.balance))), h(".fig", h("span.label", "Profit this year"), h("span.big.pos", fmt.money(profit[n - 1], true))),
            h(".fig", h("span.label", "Loan"), h("span.big", fmt.money(c.loan))), h(".fig", h("span.label", "Company value"), h("span.big", fmt.money(c.value)))),
          h(".sect", h(".sect-head", "Balance and profit per year", h("span.legend", h("i.lg.line"), "balance at year end", h("i.lg.bar"), "profit")), chart),
          h(".sect.flush", table),
          h(".sect", h(".sect-head", "Loan"), h(".row", h(".fig", { style: "width:130px" }, loanFig), slider, Btn("Repay " + fmt.money(step), { cls: "sm", on: () => setLoan(loan - step) }), Btn("Borrow " + fmt.money(step), { cls: "sm", on: () => setLoan(loan + step) })), intFig),
        ],
      };
    },
  });

  /* ---------------- The Gazette: a news reader. The chrome never changes; the picture and the tone follow the era. ---------------- */
  WM.register("gazette", {
    width: 760,
    at: (me, S) => ({ x: Math.round((S.w - me.w) / 2) + 120, y: Math.round(S.h * 0.12) }),
    build() {
      const nws = G.news;
      let cur = 0;
      const reader = h(".reader"), list = h(".stories");
      const draw = () => {
        const s = nws.stories[cur];
        clear(list); add(list, h(".issue", h("span.strong", nws.issue), h("span.caption", nws.stories.length + " stories")), nws.stories.map((x, i) => {
          const b = h("button.story", { type: "button", cls: i === cur ? "is-on" : "" }, h("span.kicker", x.kicker), h("span.hl", x.headline), h("span.caption", x.lead));
          b.addEventListener("click", () => { cur = i; sfx("ui.tab"); draw(); });
          return b;
        }), h(".grow"), h(".row.older", Btn("Earlier issues", { cls: "sm ghost", icon: "calendar" }), h(".grow"), h("span.key", "↑"), h("span.key", "↓")));
        clear(reader); add(reader,
          s.picture && h(".picture", { style: { "background-image": "url(" + nws.picture + ")" } }, h("span.chip", nws.pictureKind)),
          h(".article", h("span.kicker", s.kicker), h("h2", s.headline), h("p.lead", s.lead), s.body.map(p => h("p", p)),
            h(".row", { style: "margin-top:12px" }, Btn(s.action.label, { cls: "primary", icon: "arrow_right", on: () => WM.open(s.action.open[0], s.action.open[1]) }), Btn("Show on the map", { icon: "follow", cls: "ghost" }))));
        if (!CAPTURE) reader.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 130 });
      };
      draw();
      return { title: "The Gazette", icon: "news", sub: nws.masthead, body: h(".gazette", list, reader) };
    },
  });
})();
