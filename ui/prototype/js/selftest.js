/* Self-test: exercises every window, screen and behaviour and reports script errors.
   Run with tools/ui/selftest.sh (loads index.html?selftest and prints the result). Not loaded in normal use. */
(function () {
  "use strict";
  const { WM, Menu, Pop, Modal, Theme, Stage, Tip } = UI;
  const errors = [], log = [];
  addEventListener("error", e => errors.push(e.message + " @" + (e.filename || "").split("/").pop() + ":" + e.lineno));
  addEventListener("unhandledrejection", e => errors.push("promise: " + e.reason));
  const step = (name, fn) => { try { fn(); log.push("ok   " + name); } catch (e) { errors.push(name + ": " + e.message); log.push("FAIL " + name + ": " + e.message); } };
  const click = el => { if (!el) throw new Error("nothing to click"); el.dispatchEvent(new MouseEvent("click", { bubbles: true })); };
  const key = (k, mods = {}) => dispatchEvent(new KeyboardEvent("keydown", Object.assign({ key: k, bubbles: true }, mods)));
  const ptr = (el, type, x, y) => el.dispatchEvent(new PointerEvent(type, { bubbles: true, clientX: x, clientY: y, button: 0, pointerId: 1 }));
  const $ = s => document.querySelector(s), $$ = s => [...document.querySelectorAll(s)];
  const closeAll = () => { while (WM.list.length) WM.close(WM.list[0]); };

  /* How much of the screen the interface covers: as the game starts (calm: the docked parts and the place names),
     then with the windows of the showcase open. */
  const cover = withWindows => {
    const els = $$("#ui > .pane, .wlabel, .callout, .toast, .snack").filter(e => !e.hidden && (withWindows || !e.classList.contains("win")));
    const area = els.reduce((a, e) => { const r = e.getBoundingClientRect(); return a + r.width * r.height; }, 0);
    return Math.round((area / (innerWidth * innerHeight)) * 1000) / 10;
  };
  let coverage = "";
  step("coverage", () => {
    if (WM.list.length) throw new Error("the start state is not calm: " + WM.list.length + " window(s) open");
    if (document.querySelectorAll(".toast").length) throw new Error("the start state is not calm: a toast is up");
    const calm = cover(true);
    WM.open("lines"); WM.open("vehicle", "e3"); WM.open("liveview", "g7", { pinned: true });
    coverage = "calm start " + calm + "%, with the lines window, a vehicle window and a pinned live view open " + cover(true) + "%";
  });
  step("close all", closeAll);
  [["vehicle", "e3"], ["vehicle", "g7"], ["liveview", "g7"], ["lines"], ["line", "valley"], ["line", "quarry"], ["station", "hollowbrook"], ["town", "hollowbrook"], ["industry", "mill"], ["catalogue"], ["finances"], ["gazette"]]
    .forEach(([k, id]) => step("open " + k + (id ? ":" + id : ""), () => { const w = WM.open(k, id); if (!w.el.isConnected) throw new Error("not on stage"); }));
  step("contextual reuse", () => { const n = WM.list.length; WM.open("vehicle", "e3"); if (WM.list.length !== n) throw new Error("a second unpinned vehicle window opened"); });
  step("pin keeps a window", () => { const w = WM.list.find(x => x.kind === "vehicle"); WM.pin(w, true); const n = WM.list.length; WM.open("vehicle", "g7"); if (WM.list.length !== n + 1) throw new Error("pinned window was replaced"); });
  step("tabs", () => $$(".win .tab:not([disabled])").forEach(click));
  step("table sort", () => $$(".table th.sortable").forEach(th => { click(th); click(th); }));
  step("folds", () => $$(".fold-head").forEach(click));
  step("switches and checks", () => $$(".win .switch, .win .check").forEach(click));
  step("selects", () => $$(".win .select").slice(0, 3).forEach(s => { click(s); if (!Menu.el) throw new Error("no menu"); click(Menu.el.querySelector(".menu-item")); }));
  step("row context menu", () => { $(".table tbody tr").dispatchEvent(new MouseEvent("contextmenu", { bubbles: true, clientX: 300, clientY: 200 })); if (!Menu.el) throw new Error("no menu"); Menu.close(); });
  step("why popover and its fix", () => { Screens.why("station", { anchor: $(".callout") }); if (!Pop.el) throw new Error("no popover"); click(Pop.el.querySelector(".fix")); });
  step("why for vehicle, town, industry", () => ["vehicle:e3", "vehicle:g7", "town", "industry"].forEach(k => { Screens.why(k, { x: 500, y: 400 }); if (!Pop.el) throw new Error(k); Pop.close(); }));
  step("drag a window", () => {
    const w = WM.list[0], t = w.el.querySelector(".win-title"), r = t.getBoundingClientRect(), x0 = w.x;
    t.setPointerCapture = () => {};
    ptr(t, "pointerdown", r.left + 60, r.top + 10); ptr(t, "pointermove", r.left + 260, r.top + 90); ptr(t, "pointerup", r.left + 260, r.top + 90);
    if (w.x === x0) throw new Error("did not move");
  });
  step("tools by hotkey", () => { "12345678".split("").forEach(k => { key(k); if (!Game.tool) throw new Error("tool " + k); }); key("1"); key("w"); if (Game.option !== 1) throw new Error("option key"); });
  step("build drag, cost, undo, redo", () => {
    const w = $("#world"), b0 = Game.balance;
    w.setPointerCapture = () => {};
    ptr(w, "pointerdown", 900, 700); ptr(w, "pointermove", 1300, 760); ptr(w, "pointerup", 1300, 760);
    if (Game.balance >= b0) throw new Error("nothing was charged");
    key("z", { ctrlKey: true }); if (Game.balance !== b0) throw new Error("undo did not refund");
    key("y", { ctrlKey: true }); if (Game.balance >= b0) throw new Error("redo did not charge");
  });
  step("escape order: tool first, then a window", () => { const n = WM.list.length; key("Escape"); if (Game.tool) throw new Error("tool still on"); key("Escape"); if (WM.list.length !== n - 1) throw new Error("no window closed"); });
  step("speed keys", () => { key(" "); if (Game.speed !== 0) throw new Error("pause"); key(" "); key("="); key("-"); });
  step("panel hotkeys", () => ["v", "l", "f", "g"].forEach(k => { key(k); key(k); }));
  step("theme and scale", () => { Theme.set("light"); Theme.set("dark"); Stage.setUser(150); Stage.setUser(75); Stage.setUser(100); });
  step("tooltip", () => { Tip.show($("#toolbar .tool:nth-child(3)")); if (!Tip.el.classList.contains("show")) throw new Error("not shown"); Tip.hide(); });
  step("top bar menus", () => { click($(".tb-btn.goal")); Pop.close(); click($$("#topbar .ibtn")[1]); Menu.close(); click($$("#topbar .ibtn")[0]); click($$("#topbar .ibtn")[0]); });
  step("screens", () => {
    ["pause", "settings", "newgame", "menu", "diagram"].forEach(s => {
      Screens[s]();
      $$(".scrim .tier, .scrim .seg button, .scrim .switch, .set-nav .big-item").forEach(click);
      while (Modal.closeTop()) { /* close the stack */ }
    });
    Screens.postcard(); dispatchEvent(new KeyboardEvent("keydown", { key: "Escape" }));
  });
  step("settings: key list", () => { Screens.settings("controls"); if (!$(".key-row")) throw new Error("no key list"); Modal.closeTop(); });
  step("prototype panel", () => { click($("#proto")); if (!Menu.el) throw new Error("no menu"); Menu.close(); });
  step("minimap modes", () => $$("#minimap .tab").forEach(click));
  step("close all again", closeAll);

  const out = document.createElement("pre");
  out.id = "selftest";
  out.textContent = "SELFTEST " + (errors.length ? "FAILED" : "PASSED") + " steps=" + log.length + " errors=" + errors.length + " coverage: " + coverage + "\n" + log.join("\n") + (errors.length ? "\nERRORS\n" + errors.join("\n") : "");
  document.body.append(out);
})();
