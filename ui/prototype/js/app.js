/* Boot, global keys, and the capture switches used for the review images.
   URL switches: ?theme=dark|light  &scale=75..150  &era=1905|1960|2040  &capture (still, no stored state)  &bg=RRGGBB (flat background)
                 &open=vehicle:e3,lines,liveview:g7,...  &tool=track  &show=news,snack,why,tip,menu  &screen=menu|newgame|settings|pause|diagram */
(function () {
  "use strict";
  const { h, sfx, Stage, Theme, Tip, Keys, Menu, Pop, Modal, WM, Toast, Snack, CAPTURE, DEMO, q } = UI;
  Stage.el = document.getElementById("ui");
  Stage.fit();
  addEventListener("resize", () => Stage.fit());
  Tip.init(); Keys.init();
  HUD.build();
  Stage.fit();

  /* Escape and right-click: put away the smallest thing first. */
  function back() {
    if (Menu.close() || Pop.close() || Modal.closeTop()) return;
    if (Game.tool) return HUD.setTool(null);
    if (Game.whyMode) return HUD.setWhyMode(false);
    if (WM.closeTop()) return;
    Screens.pause();
  }
  Keys.on("Escape", "Close, cancel, then menu", back, "General");
  Keys.on("F6", "Switch theme (prototype)", () => Theme.toggle(), "Prototype");
  Keys.on("F3", "UI scale down (prototype)", () => Stage.setUser(Stage.user - 5), "Prototype");
  Keys.on("F4", "UI scale up (prototype)", () => Stage.setUser(Stage.user + 5), "Prototype");
  Keys.on("F8", "Show sound events (prototype)", () => document.body.classList.toggle("show-sfx"), "Prototype");
  document.addEventListener("contextmenu", e => e.preventDefault());

  /* &bg=808080: a flat colour instead of the game view and the live pictures, so that a capture can be compared
     pixel for pixel with the engine's interface drawn over the same colour (tools/ui/ue_compare.py). */
  if (q.get("bg")) { document.documentElement.classList.add("flat-bg"); document.getElementById("world").style.background = "#" + q.get("bg"); }

  /* What is on screen at the start: nothing but the docked parts. Windows open because the player clicks something;
     the old full layout is the showcase (&demo), for stills. */
  const showcase = DEMO && !CAPTURE;
  const openList = (q.get("open") || (showcase ? "lines,vehicle:e3,liveview:g7" : "")).split(",").filter(Boolean);
  openList.forEach(s => {                                       // kind:key:tab:pin:x:y, everything after the kind optional
    const [kind, key, tab, pin, x, y] = s.split(":");
    if (WM.kinds[kind]) WM.open(kind, key || undefined, { tab: tab || undefined, pinned: kind === "liveview" || pin === "pin", at: x ? { x: +x, y: +y } : undefined });
  });
  if (q.get("tool")) HUD.setTool(q.get("tool"));
  const show = (q.get("show") || (showcase ? "news" : "")).split(",");
  const news = () => Toast.news({ thumb: G.news.picture, kicker: "The Gazette · " + UI.fmt.date(G.date), headline: G.news.stories[0].headline, on: () => { sfx("news.open"); WM.open("gazette"); } });
  if (show.includes("news")) setTimeout(news, CAPTURE ? 0 : 1800);
  if (show.includes("snack")) { Game.tool || HUD.setTool("track"); HUD.showCost(14); Snack.show({ iconName: "check", cls: "pos", text: "Lay track: 14 tiles", detail: "−£1,680", action: { label: "Undo", key: "Ctrl+Z", on: HUD.undo } }); }
  if (show.includes("why")) setTimeout(() => Screens.why("station", { anchor: document.querySelector(".callout") }));
  if (show.includes("tip")) setTimeout(() => Tip.show(document.querySelector("#toolbar .tool:nth-child(3)")), 50);
  if (q.get("screen") && Screens[q.get("screen")]) Screens[q.get("screen")](q.get("arg"));
  if (!CAPTURE) Screens.protoPanel();
  if (q.has("selftest")) setTimeout(() => document.head.append(Object.assign(document.createElement("script"), { src: "js/selftest.js" })), 300);
})();
