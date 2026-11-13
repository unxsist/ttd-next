/* Waybill interface kit: the reusable widgets. Each builder here is one engine widget
   (docs/ui/unreal-implementation.md lists the mapping). No framework, no build step. */
(function () {
  "use strict";

  const q = new URLSearchParams(location.search);
  const CAPTURE = q.has("capture");            // review captures: no entry animations, no stored state
  const STORE_KEY = "waybill.ui.v1";

  /* ---------- Element builder ---------- */
  function h(spec, attrs, ...kids) {
    const m = spec.match(/^([a-z0-9]*)(.*)$/i);
    const el = document.createElement(m[1] || "div");
    (m[2].match(/[.#][^.#]+/g) || []).forEach(t => (t[0] === "." ? el.classList.add(t.slice(1)) : (el.id = t.slice(1))));
    if (attrs != null && (typeof attrs !== "object" || attrs.nodeType || Array.isArray(attrs))) { kids.unshift(attrs); attrs = null; }
    for (const k in attrs || {}) {
      const v = attrs[k];
      if (v == null || v === false) continue;
      if (k === "tip") setTip(el, v);
      else if (k.startsWith("on")) el.addEventListener(k.slice(2), v);
      else if (k === "style") typeof v === "string" ? (el.style.cssText = v) : Object.entries(v).forEach(([p, x]) => el.style.setProperty(p, x));
      else if (k === "cls") v.split(" ").filter(Boolean).forEach(c => el.classList.add(c));
      else if (k === "html") el.innerHTML = v;
      else if (k === "disabled" || k === "value" || k === "placeholder" || k === "type" || k === "tabIndex") el[k] = v;
      else el.setAttribute(k, v === true ? "" : v);
    }
    add(el, kids);
    return el;
  }
  function add(el, ...kids) {
    kids.flat(Infinity).forEach(k => { if (k != null && k !== false) el.append(k.nodeType ? k : document.createTextNode(String(k))); });
    return el;
  }
  function clear(el) { while (el.firstChild) el.firstChild.remove(); return el; }
  /* At 16 px and below an icon uses its simplified drawing (<name>_s) when the family has one. */
  let smallSet = null;
  const hasSmall = name => (smallSet || (smallSet = new Set((window.ICON_SHEETS || []).flatMap(s => s[1])))).has(name + "_s");
  const icon = (name, cls) => h("i.i.i-" + name + (cls && /(^| )s1[246]( |$)/.test(cls) && hasSmall(name) ? "_s" : "") + (cls ? "." + cls.split(" ").join(".") : ""));
  function setTip(el, v) {
    if (typeof v === "string") v = { t: v };
    el.dataset.tip = v.t || "";
    if (v.k) el.dataset.key = v.k;
    if (v.d) el.dataset.desc = v.d;
    if (v.x) el.dataset.extra = v.x;
    if (v.side) el.dataset.side = v.side;
  }

  /* ---------- Formats (writing rules in the design system) ---------- */
  const fmt = {
    int: n => Math.round(n).toLocaleString("en-GB"),
    money: (n, signed) => (n < 0 ? "−" : signed && n > 0 ? "+" : "") + "£" + Math.abs(Math.round(n)).toLocaleString("en-GB"),
    /* In dense tables: whole pounds below 100,000, then 118k, then 1.82m (three significant figures). */
    compact: (n, signed) => {
      const a = Math.abs(n), sign = n < 0 ? "\u2212" : signed && n > 0 ? "+" : "";
      if (a < 100000) return fmt.money(n, signed);
      return sign + "\u00A3" + (a < 1e6 ? Math.round(a / 1000) + "k" : (a / 1e6).toFixed(a < 1e7 ? 2 : 1) + "m");
    },
    pct: n => Math.round(n) + "%",
    date: d => d.d + " " + ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"][d.m] + " " + d.y,
    signCls: n => (n > 0 ? "pos" : n < 0 ? "neg" : ""),
  };

  /* ---------- Sound hooks: named events only, the engine plays the audio ---------- */
  const SOUNDS = {
    "ui.hover": "Pointer enters a button or row (very quiet tick, rate-limited)",
    "ui.press": "Any button pressed",
    "ui.toggle.on": "Switch, check or pin turned on", "ui.toggle.off": "Switch, check or pin turned off",
    "ui.tab": "Tab changed", "ui.sort": "Table sorted", "ui.slider": "Slider moved one step",
    "ui.window.open": "Window opens", "ui.window.close": "Window closes", "ui.window.snap": "Dragged window snaps to an edge",
    "ui.window.focus": "Existing window brought to the front",
    "ui.menu.open": "Menu or dropdown opens", "ui.menu.pick": "Menu item chosen",
    "ui.modal.open": "Modal or full screen opens", "ui.modal.close": "Modal or full screen closes",
    "ui.tooltip": "(silent) tooltip shown",
    "ui.error": "Action refused",
    "tool.select": "Build tool chosen", "tool.cancel": "Build tool put away",
    "build.drag": "Each new tile while dragging a build (pitch rises with length)",
    "build.confirm": "Something was built: the satisfying one", "build.remove": "Something was removed",
    "build.undo": "Undo", "build.redo": "Redo",
    "money.in": "Income booked (soft coin)", "money.out": "Money spent",
    "news.arrive": "News toast slides in", "news.open": "The Gazette opens",
    "time.pause": "Game paused", "time.resume": "Game resumed", "time.speed": "Game speed changed",
    "vehicle.buy": "Vehicle bought", "vehicle.depot": "Vehicle sent to depot", "vehicle.follow": "Camera starts following",
    "line.create": "Line created", "line.change": "Line changed", "why.open": "Why? inspector opens", "why.fix": "A suggested fix applied",
    "goal.done": "Goal completed", "theme.change": "Theme or UI scale changed",
  };
  const sfxLog = [];
  function sfx(name) {
    if (!SOUNDS[name]) console.warn("unknown sound event", name);
    sfxLog.push(name); if (sfxLog.length > 6) sfxLog.shift();
    const box = document.getElementById("sfxlog");
    if (box) box.innerHTML = "<b>Sound events</b><br>" + sfxLog.join("<br>");
  }

  /* ---------- Stored state ---------- */
  const store = {
    data: (() => { if (CAPTURE) return {}; try { return JSON.parse(localStorage.getItem(STORE_KEY)) || {}; } catch (e) { return {}; } })(),
    get(k, d) { return k in this.data ? this.data[k] : d; },
    set(k, v) { this.data[k] = v; if (!CAPTURE) try { localStorage.setItem(STORE_KEY, JSON.stringify(this.data)); } catch (e) { /* private mode */ } },
  };

  /* ---------- Stage: reference 2560 x 1440, automatic scale by screen height times the player's UI scale ---------- */
  const Stage = {
    el: null, scale: 1, user: +q.get("scale") || store.get("scale", 100), w: 2560, h: 1440, listeners: [],
    /* The viewport. Review captures pass the size (&vw=&vh=) because headless Chromium reports it late. */
    vw() { return CAPTURE ? +q.get("vw") || 2560 : innerWidth; },
    vh() { return CAPTURE ? +q.get("vh") || 1440 : innerHeight; },
    /* Automatic scale: 100 % at 1440 lines, in proportion to the screen height, never below 85 % (1080p), in steps of 5 %. */
    auto() { return Math.min(2, Math.max(0.85, Math.round(this.vh() / 1440 / 0.05) * 0.05)); },
    fit() {
      this.scale = this.auto() * this.user / 100;
      this.w = this.vw() / this.scale; this.h = this.vh() / this.scale;
      Object.assign(this.el.style, { width: this.w + "px", height: this.h + "px", transform: this.scale === 1 ? "" : "scale(" + this.scale + ")" });
      this.listeners.forEach(f => f());
    },
    setUser(pct) { this.user = Math.min(150, Math.max(75, pct)); store.set("scale", this.user); this.fit(); sfx("theme.change"); },
    rect(el) { const r = el.getBoundingClientRect(), s = this.scale; return { x: r.left / s, y: r.top / s, w: r.width / s, h: r.height / s }; },
    pt(e) { return { x: e.clientX / this.scale, y: e.clientY / this.scale }; },
    onFit(f) { this.listeners.push(f); },
  };

  /* ---------- Theme ---------- */
  const Theme = {
    get: () => document.documentElement.dataset.theme,
    set(t) { document.documentElement.dataset.theme = t; store.set("theme", t); sfx("theme.change"); (Theme.listeners || []).forEach(f => f(t)); },
    toggle() { Theme.set(Theme.get() === "dark" ? "light" : "dark"); },
    listeners: [],
  };
  document.documentElement.dataset.theme = q.get("theme") || store.get("theme", "dark");
  if (CAPTURE) document.documentElement.classList.add("capture");
  /* Calm by default (docs/ui/design-system.md): the game starts with the top bar, the build bar and the mini-map and
     nothing else. The showcase (windows open, news, the goal chip, the callout, the numbers on the labels) is asked
     for with &demo; review captures (&capture) keep it, they compare single parts. */
  const DEMO = CAPTURE || q.has("demo");
  if (!DEMO) document.documentElement.classList.add("calm");

  /* ---------- Tooltip: after a short delay, at once when moving between neighbours ---------- */
  const Tip = {
    el: null, timer: 0, target: null, lastHide: 0,
    init() {
      this.el = h(".tip.pane-over");
      Stage.el.append(this.el);
      document.addEventListener("pointerover", e => {
        const t = e.target.closest && e.target.closest("[data-tip]");
        if (t === this.target) return;
        this.hide();
        if (!t || !t.dataset.tip) return;
        this.target = t;
        const warm = performance.now() - this.lastHide < 400;
        this.timer = setTimeout(() => this.show(t), warm ? 60 : 350);
      });
      document.addEventListener("pointerdown", () => this.hide(), true);
      /* The hover tick: once per control, at most eight a second. */
      let lastHover = null, lastTick = 0;
      document.addEventListener("pointerover", e => {
        const c = e.target.closest && e.target.closest("button, .table tbody tr, .list-row.click, .wlabel");
        if (c && c !== lastHover && performance.now() - lastTick > 120) { lastTick = performance.now(); sfx("ui.hover"); }
        lastHover = c;
      });
      document.addEventListener("keydown", () => this.hide(), true);
      document.addEventListener("wheel", () => this.hide(), true);
    },
    show(t) {
      if (!t.isConnected) return;
      const d = t.dataset;
      clear(this.el);
      add(this.el, h(".head", d.tip, d.key && h("span.key", d.key)), d.desc && h(".desc", d.desc),
        d.extra && h(".extra", d.extra.split("|").map(s => h("span", s))));
      this.el.style.left = "0px"; this.el.style.top = "0px";
      const r = Stage.rect(t), me = Stage.rect(this.el);
      const side = d.side || (r.y > Stage.h * 0.6 ? "top" : "bottom");
      let x = r.x + r.w / 2 - me.w / 2, y = side === "top" ? r.y - me.h - 8 : r.y + r.h + 8;
      const strip = document.getElementById("toolopts");            // a build-bar tooltip sits above the options strip, not on it
      if (strip && !strip.hidden && t.closest("#toolbar")) y = Stage.rect(strip).y - me.h - 6;
      if (side === "left") { x = r.x - me.w - 8; y = r.y + r.h / 2 - me.h / 2; }
      if (side === "right") { x = r.x + r.w + 8; y = r.y + r.h / 2 - me.h / 2; }
      x = Math.max(6, Math.min(Stage.w - me.w - 6, x)); y = Math.max(6, Math.min(Stage.h - me.h - 6, y));
      this.el.style.left = Math.round(x) + "px"; this.el.style.top = Math.round(y) + "px";
      this.el.classList.add("show");
    },
    hide() {
      clearTimeout(this.timer);
      if (this.el.classList.contains("show")) this.lastHide = performance.now();
      this.el.classList.remove("show"); this.target = null;
    },
  };

  /* ---------- Hotkeys: one registry, shown in tooltips and listed in Settings ---------- */
  const Keys = {
    map: new Map(), list: [],
    on(combo, label, fn, group) { this.map.set(combo.toLowerCase(), fn); this.list.push({ combo, label, group: group || "General" }); },
    init() {
      addEventListener("keydown", e => {
        if (e.target.matches && e.target.matches("input, textarea")) { if (e.key === "Escape") e.target.blur(); return; }
        let k = e.key.length === 1 ? e.key.toLowerCase() : e.key;
        if (k === " ") k = "Space";
        const combo = ((e.ctrlKey || e.metaKey) ? "ctrl+" : "") + (e.shiftKey && k.length > 1 || (e.shiftKey && (e.ctrlKey || e.metaKey)) ? "shift+" : "") + k.toLowerCase();
        /* A key shown on a button works where that button is: first in the popover or modal on top, which takes
           every other key too; then the global hotkeys; then the buttons of the focused window. */
        const chip = ((e.ctrlKey || e.metaKey) ? "Ctrl+" : "") + (k === "Escape" ? "Esc" : k.length === 1 ? k.toUpperCase() : k);
        const press = root => { const c = [...root.querySelectorAll("button:not([disabled]) .key")].find(x => x.textContent === chip); if (c) { e.preventDefault(); c.closest("button").click(); } return !!c; };
        const top = Pop.el || (Modal.stack.length ? Modal.stack[Modal.stack.length - 1].el : null);
        if (top && !Menu.el) { if (press(top)) return; if (k !== "Escape" && !/^F\d+$/.test(k)) return; }
        const fn = this.map.get(combo);
        if (fn) { e.preventDefault(); return fn(e); }
        const win = WM.list.find(w => w.el.classList.contains("focus"));
        if (win && !Menu.el) press(win.el);
      });
    },
  };

  /* ---------- Small controls ---------- */
  function Btn(label, opts = {}) {
    const b = h("button.btn", { cls: opts.cls, tip: opts.tip, disabled: opts.disabled, type: "button" },
      opts.icon && icon(opts.icon, "s16"), label, opts.key && h("span.key", opts.key));
    b.addEventListener("click", e => { sfx(opts.sfx || "ui.press"); opts.on && opts.on(e, b); });
    return b;
  }
  function IBtn(name, opts = {}) {
    const b = h("button.ibtn", { cls: opts.cls, tip: opts.tip, disabled: opts.disabled, type: "button" }, icon(name), opts.badge && h("span.dot", opts.badge));
    b.addEventListener("click", e => { sfx(opts.sfx || "ui.press"); opts.on && opts.on(e, b); });
    return b;
  }
  function Switch(on, onChange, tip) {
    const b = h("button.switch", { type: "button", tip, role: "switch" });
    const set = v => { b.classList.toggle("is-on", v); b.setAttribute("aria-checked", v); };
    set(on);
    b.addEventListener("click", () => { on = !on; set(on); sfx(on ? "ui.toggle.on" : "ui.toggle.off"); onChange && onChange(on); });
    return b;
  }
  function Check(on, onChange) {
    const b = h("button.check", { type: "button", role: "checkbox" }, icon("check"));
    b.classList.toggle("is-on", on);
    b.addEventListener("click", () => { on = !on; b.classList.toggle("is-on", on); sfx(on ? "ui.toggle.on" : "ui.toggle.off"); onChange && onChange(on); });
    return b;
  }
  function Seg(options, value, onChange, cls) {
    const el = h(".seg", { cls });
    options.forEach(o => {
      const b = h("button", { type: "button", tip: o.tip }, o.icon && icon(o.icon), o.label);
      b.classList.toggle("is-on", o.id === value);
      b.addEventListener("click", () => { el.set(o.id); sfx("ui.press"); onChange && onChange(o.id); });
      b._id = o.id; el.append(b);
    });
    el.set = id => [...el.children].forEach(c => c.classList.toggle("is-on", c._id === id));
    return el;
  }
  function Slider({ min = 0, max = 100, step = 1, value = 0, onInput, ticks }) {
    const el = h(".slider", { tabIndex: 0, role: "slider" }, ticks && h(".ticks", { style: { "--n": ticks } }), h("i"), h("b"));
    const set = (v, fire) => {
      v = Math.min(max, Math.max(min, Math.round(v / step) * step));
      if (v !== value && fire) sfx("ui.slider");
      value = v; el.style.setProperty("--v", ((v - min) / (max - min)) * 100 + "%");
      if (fire && onInput) onInput(v);
    };
    set(value);
    const at = e => { const r = el.getBoundingClientRect(); set(min + ((e.clientX - r.left) / r.width) * (max - min), true); };
    el.addEventListener("pointerdown", e => { el.setPointerCapture(e.pointerId); el.classList.add("dragging"); at(e); });
    el.addEventListener("pointermove", e => el.classList.contains("dragging") && at(e));
    el.addEventListener("pointerup", () => el.classList.remove("dragging"));
    el.addEventListener("keydown", e => { if (e.key === "ArrowLeft") set(value - step, true); if (e.key === "ArrowRight") set(value + step, true); });
    el.addEventListener("wheel", e => { e.preventDefault(); set(value - Math.sign(e.deltaY) * step, true); }, { passive: false });
    el.set = v => set(v);
    return el;
  }
  function Select(options, value, onChange, width) {
    const lab = h("span.ell");
    const b = h("button.select", { type: "button", style: width ? { width: width + "px" } : null }, lab, icon("chevron_down"));
    const set = v => { value = v; lab.textContent = (options.find(o => o.id === v) || options[0]).label; };
    set(value);
    b.addEventListener("click", () => {
      b.classList.add("is-open");
      Menu.open(options.map(o => ({ label: o.label, checked: o.id === value, on: () => { set(o.id); onChange && onChange(o.id); } })),
        { anchor: b, minWidth: Stage.rect(b).w, onClose: () => b.classList.remove("is-open") });
    });
    return b;
  }
  function Bar(pct, cls, mark) {
    return h(".bar", { cls, style: { "--v": Math.max(0, Math.min(100, pct)) + "%", "--m": mark != null ? mark + "%" : null } }, h("i"), mark != null && h("b"));
  }
  /* Text on a line colour is white or near-black, whichever reads better on that colour. */
  const inkCache = {};
  function darkInk(n) {
    if (!(n in inkCache)) {
      const c = getComputedStyle(document.documentElement).getPropertyValue("--ln-" + n).trim();
      const [r, g, b] = [1, 3, 5].map(i => parseInt(c.substr(i, 2), 16) / 255).map(v => (v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4)));
      inkCache[n] = 0.2126 * r + 0.7152 * g + 0.0722 * b > 0.36;
    }
    return inkCache[n];
  }
  function Pill(line, click) {
    return h("span.pill", { cls: (darkInk(line.colour) ? "dark-ink " : "") + (click ? "click" : ""), style: { "--c": "var(--ln-" + line.colour + ")" }, onclick: click }, line.name);
  }
  function Code(line) {
    return h("span.code", { cls: darkInk(line.colour) ? "dark-ink" : "", style: { "--c": "var(--ln-" + line.colour + ")" } }, line.code);
  }

  /* ---------- Sparkline and charts (data drawn by code; never icons or pictures) ---------- */
  const SVG = "http://www.w3.org/2000/svg";
  function svg(tag, attrs, ...kids) {
    const el = document.createElementNS(SVG, tag);
    for (const k in attrs || {}) el.setAttribute(k, attrs[k]);
    kids.flat(Infinity).forEach(k => k && el.append(k));
    return el;
  }
  function Spark(values, { w = 56, hgt = 16, cls = "", area = false, zero = false } = {}) {
    let lo = Math.min(...values), hi = Math.max(...values);
    if (zero) { lo = Math.min(lo, 0); hi = Math.max(hi, 0); }
    const span = hi - lo || 1, n = values.length - 1;
    const pt = (v, i) => [(i / n) * (w - 3) + 1, hgt - 2 - ((v - lo) / span) * (hgt - 4)];
    const pts = values.map(pt);
    const d = pts.map((p, i) => (i ? "L" : "M") + p[0].toFixed(1) + " " + p[1].toFixed(1)).join(" ");
    return svg("svg", { class: "spark " + cls, width: w, height: hgt, viewBox: `0 0 ${w} ${hgt}` },
      area && svg("path", { class: "area", d: d + ` L${pts[n][0]} ${hgt} L1 ${hgt} Z` }),
      svg("path", { d }), svg("circle", { cx: pts[n][0], cy: pts[n][1], r: 1.6 }));
  }

  /* ---------- Rolling numbers ---------- */
  function roll(el, to, format = fmt.int, ms) {
    const from = el._v == null ? to : el._v;
    el._v = to;
    if (CAPTURE || from === to) { el.textContent = format(to); return; }
    const t0 = performance.now(), dur = ms || 450;
    cancelAnimationFrame(el._raf);
    const step = t => {
      const k = Math.min(1, (t - t0) / dur), e = 1 - Math.pow(1 - k, 3);
      el.textContent = format(from + (to - from) * e);
      if (k < 1) el._raf = requestAnimationFrame(step);
    };
    el._raf = requestAnimationFrame(step);
  }
  function flash(el, cls) { el.classList.remove("flash-pos", "flash-neg"); void el.offsetWidth; el.classList.add(cls); }

  /* ---------- Tabs ---------- */
  function Tabs(defs, active, onChange, cls) {
    const bar = h(".tabs", { cls, role: "tablist" });
    defs.forEach(d => {
      const b = h("button.tab", { type: "button", role: "tab", tip: d.tip, disabled: d.disabled }, d.icon && icon(d.icon, "s14"), d.label, d.count != null && h("span.count", d.count));
      b._id = d.id;
      b.addEventListener("click", () => { if (b._id === active) return; bar.set(d.id); sfx("ui.tab"); onChange && onChange(d.id); });
      bar.append(b);
    });
    bar.set = id => { active = id; [...bar.children].forEach(c => c.classList.toggle("is-on", c._id === id)); };
    bar.set(active);
    return bar;
  }
  function TabView(defs, active, cls) {
    const body = h(".tabview.col.grow");
    const show = id => { clear(body); const d = defs.find(x => x.id === id); const c = d.build(); add(body, c); if (!CAPTURE) body.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 110, easing: "ease-out" }); };
    const bar = Tabs(defs, active, show, cls);
    show(active);
    return { bar, body, show: id => { bar.set(id); show(id); } };
  }

  /* ---------- Table: dense, sortable, rows open things, right-click opens a menu ---------- */
  function Table({ cols, rows, sort, onRow, onMenu, selected, foot, dense, rowTip }) {
    const tb = h("tbody"), headRow = h("tr");
    const table = h("table.table", { cls: dense ? "dense" : "" }, h("colgroup", cols.map(c => h("col", { style: c.w ? { width: c.w + "px" } : null }))), h("thead", headRow), tb);
    let state = sort ? { ...sort } : null;
    const draw = () => {
      clear(tb);
      let list = rows.slice();
      if (state) {
        const c = cols.find(x => x.id === state.col);
        list.sort((a, b) => { const x = c.get(a), y = c.get(b); return (x > y ? 1 : x < y ? -1 : 0) * (state.dir === "asc" ? 1 : -1); });
      }
      list.forEach(r => {
        const tr = h("tr", { cls: (selected && selected(r) ? "is-on " : "") + (r.off ? "is-off" : ""), tip: rowTip && rowTip(r) },
          cols.map(c => h("td", { cls: (c.num ? "num " : "") + (c.cls || "") }, c.cell ? c.cell(r) : c.get(r))));
        if (onRow) tr.addEventListener("click", e => { sfx("ui.press"); onRow(r, e, tr); });
        if (onMenu) tr.addEventListener("contextmenu", e => { e.preventDefault(); e.stopPropagation(); onMenu(r, e); });
        tb.append(tr);
      });
      [...headRow.children].forEach((th, i) => {
        th.classList.toggle("sorted", !!state && cols[i].id === state.col);
        th.classList.toggle("asc", !!state && cols[i].id === state.col && state.dir === "asc");
      });
    };
    cols.forEach(c => {
      const th = h("th", { cls: (c.num ? "num " : "") + (c.get && c.sort !== false ? "sortable" : ""), tip: c.tip }, c.label, c.get && c.sort !== false && icon("chevron_down"));
      if (c.get && c.sort !== false) th.addEventListener("click", () => {
        state = state && state.col === c.id ? { col: c.id, dir: state.dir === "desc" ? "asc" : "desc" } : { col: c.id, dir: c.num ? "desc" : "asc" };
        sfx("ui.sort"); draw();
      });
      headRow.append(th);
    });
    if (foot) table.append(h("tfoot", h("tr", foot.map((f, i) => h("td", { cls: cols[i] && cols[i].num ? "num" : "" }, f)))));
    draw();
    table.redraw = draw;
    return table;
  }

  /* ---------- Menu (context menu and dropdown) ---------- */
  const Menu = {
    el: null, onClose: null,
    open(items, { x, y, anchor, minWidth, onClose } = {}) {
      this.close();
      const el = (this.el = h(".menu.pane-over", { role: "menu" }));
      items.forEach(it => {
        if (it === "-") return el.append(h(".sep-h"));
        if (it.head) return el.append(h(".menu-head", it.head));
        const b = h("button.menu-item", { type: "button", cls: (it.danger ? "danger " : "") + (it.checked ? "is-on" : ""), disabled: it.disabled },
          h("span.lead", it.icon ? icon(it.icon, "s16") : it.checked ? icon("check", "s14") : null), h("span.grow", it.label), it.key && h("span.key", it.key));
        b.addEventListener("click", () => { this.close(); sfx("ui.menu.pick"); it.on && it.on(); });
        el.append(b);
      });
      if (minWidth) el.style.minWidth = minWidth + "px";
      Stage.el.append(el);
      const me = Stage.rect(el);
      if (anchor) { const r = Stage.rect(anchor); x = r.x; y = r.y + r.h + 4; if (y + me.h > Stage.h - 6) y = r.y - me.h - 4; }
      el.style.left = Math.round(Math.max(6, Math.min(Stage.w - me.w - 6, x))) + "px";
      el.style.top = Math.round(Math.max(6, Math.min(Stage.h - me.h - 6, y))) + "px";
      this.onClose = onClose; sfx("ui.menu.open");
      /* Arrow keys move through the items, Enter picks. */
      this._key = e => {
        if (!["ArrowDown", "ArrowUp", "Enter"].includes(e.key)) return;
        e.preventDefault(); e.stopPropagation();
        const list = [...el.querySelectorAll(".menu-item:not([disabled])")], i = list.indexOf(el.querySelector(".is-hot"));
        if (e.key === "Enter") return i >= 0 && list[i].click();
        list.forEach(b => b.classList.remove("is-hot"));
        list[(i + (e.key === "ArrowDown" ? 1 : -1) + list.length) % list.length].classList.add("is-hot");
      };
      addEventListener("keydown", this._key, true);
      setTimeout(() => document.addEventListener("pointerdown", this._out = e => { if (!el.contains(e.target)) this.close(); }, true));
    },
    close() {
      if (!this.el) return false;
      this.el.remove(); this.el = null;
      document.removeEventListener("pointerdown", this._out, true);
      removeEventListener("keydown", this._key, true);
      if (this.onClose) this.onClose(); this.onClose = null;
      return true;
    },
  };

  /* ---------- Popover (the Why? inspector uses it) ---------- */
  const Pop = {
    el: null,
    open(content, { x, y, anchor, width } = {}) {
      this.close();
      const el = (this.el = h(".pop.pane-over", { style: width ? { width: width + "px" } : null }, content));
      Stage.el.append(el);
      const me = Stage.rect(el);
      if (anchor) { const r = Stage.rect(anchor); x = r.x; y = r.y + r.h + 6; if (y + me.h > Stage.h - 8) y = r.y - me.h - 6; }
      el.style.left = Math.round(Math.max(8, Math.min(Stage.w - me.w - 8, x))) + "px";
      el.style.top = Math.round(Math.max(44, Math.min(Stage.h - me.h - 8, y))) + "px";
      setTimeout(() => document.addEventListener("pointerdown", this._out = e => { if (this.el && !this.el.contains(e.target) && !(Menu.el && Menu.el.contains(e.target))) this.close(); }, true));
      return el;
    },
    close() { if (!this.el) return false; this.el.remove(); this.el = null; document.removeEventListener("pointerdown", this._out, true); return true; },
  };

  /* ---------- Toasts (news, top right) and snacks (confirmations with undo, bottom centre) ---------- */
  const Toast = {
    news({ thumb, kicker, headline, on, ms = 9000 }) {
      const box = document.getElementById("toasts");
      const el = h(".toast.pane.click", { tip: { t: "Open the Gazette", k: "G", side: "left" } },
        thumb && h(".thumb", { style: { "background-image": "url(" + thumb + ")" } }),
        h(".col.grow", h(".kicker", icon("news"), kicker), h(".headline", headline)),
        !CAPTURE && h("i.timer", { style: { "animation-duration": ms + "ms" } }));
      const close = () => { if (!el.isConnected) return; el.classList.add("leaving"); setTimeout(() => el.remove(), 160); };
      el.addEventListener("click", () => { close(); on && on(); });
      el.addEventListener("contextmenu", e => { e.preventDefault(); close(); });
      box.prepend(el); sfx("news.arrive");
      if (!CAPTURE) setTimeout(close, ms);
      return el;
    },
  };
  const Snack = {
    show({ iconName = "check", text, detail, action, ms = 7000, cls }) {
      const box = document.getElementById("snack");
      [...box.children].forEach(c => c.remove());
      const el = h(".snack.pane", icon(iconName, cls), h("span.strong", text), detail && h("span.t2", detail),
        action ? Btn(action.label, { cls: "sm", key: action.key, on: () => { close(); action.on(); } }) : h("span", { style: "width:4px" }),
        !CAPTURE && h("i.timer", { style: { "animation-duration": ms + "ms" } }));
      const close = () => { if (!el.isConnected) return; el.classList.add("leaving"); setTimeout(() => el.remove(), 140); };
      box.append(el);
      if (!CAPTURE) setTimeout(close, ms);
      el.close = close;
      return el;
    },
  };

  /* ---------- Modal and full-screen layer ---------- */
  const Modal = {
    stack: [],
    open({ title, iconName, body, foot, width, cls, bare, onClose }) {
      const box = bare ? body : h(".modal.pane-over", { cls, style: width ? { width: width + "px" } : null },
        title && h(".win-title", iconName && icon(iconName), h("span.name", { style: "color:var(--text)" }, title),
          h(".tools", IBtn("close", { cls: "sm", tip: { t: "Close", k: "Esc" }, on: () => m.close() }))),
        h(".win-body", body), foot && h(".win-foot", foot));
      const scrim = h(".scrim", box);
      const m = { el: scrim, close: () => { if (!scrim.isConnected) return; this.stack = this.stack.filter(x => x !== m); scrim.classList.add("leaving"); setTimeout(() => scrim.remove(), CAPTURE ? 0 : 120); sfx("ui.modal.close"); onClose && onClose(); } };
      scrim.addEventListener("pointerdown", e => { if (e.target === scrim && !bare) m.close(); });
      Stage.el.append(scrim); this.stack.push(m); sfx("ui.modal.open");
      return m;
    },
    closeTop() { const m = this.stack[this.stack.length - 1]; if (m) m.close(); return !!m; },
  };

  /* ---------- Window manager: contextual windows that drag, snap, pin, stack and remember their place ---------- */
  const WM = {
    list: [], z: 20, kinds: {},
    register(kind, def) { this.kinds[kind] = def; },
    /* Opens the window for one thing. An unpinned window of the same kind is reused in place; a pinned one stays. */
    open(kind, key, opts = {}) {
      const id = kind + (key != null ? ":" + key : "");
      const have = this.list.find(w => w.id === id);
      if (have) { this.focus(have); have.el.classList.remove("nudge"); void have.el.offsetWidth; have.el.classList.add("nudge"); sfx("ui.window.focus"); if (opts.tab && have.showTab) have.showTab(opts.tab); return have; }
      const def = this.kinds[kind];
      const reuse = !def.multi && this.list.find(w => w.kind === kind && !w.pinned);
      const win = reuse || { el: h(".win.pane"), pinned: false };
      Object.assign(win, { id, kind, key, def });
      this.fill(win, opts);
      if (reuse) { win.el.classList.remove("swap"); void win.el.offsetWidth; win.el.classList.add("swap"); this.focus(win); sfx("ui.tab"); return win; }
      Stage.el.append(win.el);
      const saved = store.get("pos", {})[kind], me = Stage.rect(win.el);
      const n = this.list.filter(w => w.kind === kind).length;
      let p = opts.at || (n === 0 && saved) || (def.at ? def.at(me, Stage) : { x: 400, y: 80 });
      p = { x: p.x + (opts.at ? 0 : n * 24), y: p.y + (opts.at ? 0 : n * 24) };
      this.place(win, Math.min(p.x, Stage.w - me.w - 8), Math.max(44, Math.min(p.y, Stage.h - me.h - 8)));
      this.list.push(win);
      if (opts.pinned || (n === 0 && store.get("pinned", {})[kind])) this.pin(win, true, true);
      win.el.addEventListener("pointerdown", () => this.focus(win), true);
      if (!CAPTURE) { win.el.classList.add("opening"); setTimeout(() => win.el.classList.remove("opening"), 160); }
      this.focus(win); sfx("ui.window.open");
      return win;
    },
    fill(win, opts) {
      const c = win.def.build(win.key, win, opts);
      win.el.style.width = (c.width || win.def.width || 380) + "px";
      const title = h(".win-title",
        c.icon && icon(c.icon, "s16"), h("span.name.ell", c.title), c.pill, c.sub && h("span.sub.ell", c.sub),
        h(".tools",
          c.why && IBtn("why", { cls: "sm", tip: { t: "Why?", d: c.whyTip || "Explain what is going on here." }, on: (e, b) => c.why(b) }),
          win.pinBtn = IBtn("pin", { cls: "sm", tip: { t: "Pin", d: "A pinned window stays open when you look at something else." }, on: () => this.pin(win, !win.pinned) }),
          IBtn("close", { cls: "sm", tip: { t: "Close", k: "Esc" }, on: () => this.close(win) })));
      const kids = [title, c.top, c.tabs && c.tabs.bar, h(".win-body", c.tabs ? c.tabs.body : c.body), c.foot && h(".win-foot", c.foot)];
      clear(win.el); add(win.el, kids);
      win.showTab = c.tabs ? c.tabs.show : null;
      this.pin(win, win.pinned, true);
      this.drag(win, title);
      title.addEventListener("contextmenu", e => { e.preventDefault(); this.close(win); });
    },
    place(win, x, y) {
      const r = Stage.rect(win.el);
      x = Math.round(Math.max(-(r.w - 96), Math.min(Stage.w - 96, x))); y = Math.round(Math.max(40, Math.min(Stage.h - 32, y)));
      win.x = x; win.y = y; win.el.style.left = x + "px"; win.el.style.top = y + "px";
    },
    focus(win) {
      win.el.style.zIndex = ++this.z;
      this.list.forEach(w => w.el.classList.toggle("focus", w === win));
      win.el.classList.add("focus");
    },
    pin(win, on, quiet) {
      win.pinned = on; win.el.classList.toggle("pinned", on);
      if (win.pinBtn) {
        win.pinBtn.classList.toggle("is-on", on);
        clear(win.pinBtn).append(icon(on ? "unpin" : "pin"));
        setTip(win.pinBtn, on ? { t: "Unpin", d: "Let this window be replaced by the next thing you look at." } : { t: "Pin", d: "A pinned window stays open when you look at something else." });
      }
      if (!quiet) { sfx(on ? "ui.toggle.on" : "ui.toggle.off"); const p = store.get("pinned", {}); p[win.kind] = on; store.set("pinned", p); }
    },
    close(win) {
      if (!this.list.includes(win)) return;
      this.list = this.list.filter(w => w !== win);
      sfx("ui.window.close");
      win.def.onClose && win.def.onClose(win);
      if (CAPTURE) return win.el.remove();
      win.el.classList.add("closing"); setTimeout(() => win.el.remove(), 100);
    },
    closeKind(kind) { this.list.filter(w => w.kind === kind).forEach(w => this.close(w)); },
    toggle(kind, key, opts) { const w = this.list.find(x => x.kind === kind && (key == null || x.key === key)); if (w) this.close(w); else this.open(kind, key, opts); },
    /* Escape closes the front-most unpinned window. */
    closeTop() {
      const w = this.list.filter(x => !x.pinned).sort((a, b) => b.el.style.zIndex - a.el.style.zIndex)[0];
      if (w) this.close(w);
      return !!w;
    },
    drag(win, handle) {
      handle.addEventListener("pointerdown", e => {
        if (e.button !== 0 || e.target.closest("button, .pill")) return;
        const p0 = Stage.pt(e), x0 = win.x, y0 = win.y;
        let moved = false, snapped = "";
        handle.setPointerCapture(e.pointerId);
        const move = ev => {
          const p = Stage.pt(ev);
          if (!moved && Math.abs(p.x - p0.x) + Math.abs(p.y - p0.y) < 3) return;
          moved = true; win.el.classList.add("dragging");
          const me = Stage.rect(win.el);
          let x = x0 + p.x - p0.x, y = y0 + p.y - p0.y;
          const xs = [8, Stage.w - me.w - 8], ys = [44, Stage.h - me.h - 8];
          this.list.forEach(o => {
            if (o === win) return;
            const r = Stage.rect(o.el);
            xs.push(r.x, r.x + r.w + 4, r.x - me.w - 4, r.x + r.w - me.w);
            ys.push(r.y, r.y + r.h + 4, r.y - me.h - 4, r.y + r.h - me.h);
          });
          const sx = ev.altKey ? null : xs.find(v => Math.abs(v - x) < 8), sy = ev.altKey ? null : ys.find(v => Math.abs(v - y) < 8);
          if (sx != null) x = sx; if (sy != null) y = sy;
          const tag = (sx != null ? "x" + sx : "") + (sy != null ? "y" + sy : "");
          if (tag && tag !== snapped) sfx("ui.window.snap");
          snapped = tag;
          this.place(win, x, y);
        };
        const up = () => {
          handle.removeEventListener("pointermove", move); handle.removeEventListener("pointerup", up);
          win.el.classList.remove("dragging");
          if (moved) { const pos = store.get("pos", {}); pos[win.kind] = { x: win.x, y: win.y }; store.set("pos", pos); }
        };
        handle.addEventListener("pointermove", move); handle.addEventListener("pointerup", up);
      });
    },
    refit() { this.list.forEach(w => this.place(w, w.x, w.y)); },
  };
  Stage.onFit(() => WM.refit());

  window.UI = { DEMO, h, add, clear, icon, fmt, sfx, SOUNDS, store, Stage, Theme, Tip, Keys, Btn, IBtn, Switch, Check, Seg, Slider, Select, Bar, Pill, Code,
    Spark, svg, roll, flash, Tabs, TabView, Table, Menu, Pop, Toast, Snack, Modal, WM, CAPTURE, q };
})();
