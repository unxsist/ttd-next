(function () {
  "use strict";
  const S = (window.Screens = window.Screens || {});
  ["why", "pause", "diagram", "postcard", "protoPanel", "menu", "newgame", "settings"].forEach(k => (S[k] = S[k] || function () {}));
})();
