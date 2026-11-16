// Shared by the three directions: the sample game (one company, 1907), the world pictures of each moment and where
// the places stand on them, the world's labels and the guide. Only structure differs between a.html, b.html, c.html.
const Q = new URLSearchParams(location.search);
const MOMENT = Q.get('m') || 'calm';          // calm | build | train | newgame
const $ui = () => document.getElementById('ui');
const Z = 1.15;          // the interface's size (revisit.css): world positions are screen pixels, the interface's are divided by it

// The world behind each moment: real frames from the game (tools/guide/bg1.txt), HUD off, 3440 x 1440.
// Places are where the anchors of the world's labels project in that frame (pixels).
const SCENES = {
  calm:    { img: 'img/bg_calm.jpg',  places: [] },
  build:   { img: 'img/bg_calm.jpg', places: [], from: null, to: null, pointer: null },
  train:   { img: 'img/bg_calm.jpg', places: [] },
  newgame: { img: 'img/bg_calm.jpg',  places: [] },
  vehicles: { img: 'img/bg_calm.jpg', places: [] },
};
if (window.SCENE_POS) { for (const k in window.SCENE_POS) Object.assign(SCENES[k], window.SCENE_POS[k]); }

const CO = { name: 'Marlvale Railway', money: '£214,380', month: '+£6,920', date: '14 May 1907', era: 'Victorian and Edwardian', speed: 1 };
const LINE = { name: 'Madderbridge – Long Lingholt', code: '1', colour: 'var(--ln-2)', hex: '#71A8FE',
  stops: [['Madderbridge', 0], ['Elmby Halt', 41], ['Long Lingholt', 100]], trains: [[22, 'T3', true], [71, 'T5', false]] };
const TRAIN = { name: 'Plover 3', model: 'Plover 2-4-0, steam', state: 'Running to Long Lingholt', speed: '62 km/h', load: 96, cap: 132,
  rel: 88, age: '2 of 30 years', income: '£18,420', cost: '£6,910', profit: '+£11,510', last: '+£9,840',
  months: [4, 6, 5, 7, -2, 8, 9, 7, 10, 11, 9, 12] };

function el(html) { const t = document.createElement('template'); t.innerHTML = html.trim(); return t.content.firstChild; }
function add(html) { const e = el(html); $ui().appendChild(e); return e; }
function icon(name, size = 16, cls = '') { return `<i class="i i-${name} s${size} ${cls}"></i>`; }
function key(k) { return `<span class="key">${k}</span>`; }

function world(dim) {
  const w = document.getElementById('world');
  w.style.backgroundImage = `url(${SCENES[MOMENT].img})`;
  if (dim) w.classList.add('dim');
}
// The world's labels, standing on their anchors.
function places(skip = []) {
  for (const p of SCENES[MOMENT].places || []) {
    if (skip.includes(p.name)) continue;
    add(`<div class="wl ${p.sel ? 'sel' : ''}" style="left:${p.x / Z}px;top:${p.y / Z}px"><div class="chip">${icon(p.icon || 'town', 14, 't2')}${p.name}${p.n ? `<span class="n">${p.n}</span>` : ''}</div><div class="lead"></div><div class="dot"></div></div>`);
  }
}
// The guide in the world: chips over the places, the dashed way between them, rings at their feet.
function guideMarks() {
  const S = SCENES[MOMENT];
  if (S.from && S.toEdge) {
    // The second town is off screen: the way runs to an accent chip at the edge that points there (the game's own).
    const a = { x: S.from.x / Z, y: S.from.y / Z }, e = { x: S.toEdge.x / Z, y: S.toEdge.y / Z };
    const dx = e.x - a.x, dy = e.y - a.y, len = Math.hypot(dx, dy) - 120;
    add(`<div class="path" style="left:${a.x}px;top:${a.y}px;width:${len}px;transform:rotate(${Math.atan2(dy, dx)}rad)"></div>`);
    add(`<div class="ring" style="left:${a.x}px;top:${a.y}px"></div>`);
    add(`<div class="mark" style="left:${a.x}px;top:${a.y - 44}px"><div class="chip">From here</div><div class="notch"></div></div>`);
    add(`<div class="abs row" style="left:${e.x}px;top:${e.y}px;transform:translate(-100%,-50%);height:26px;padding:0 10px 0 8px;border-radius:13px;background:var(--accent);color:var(--text-on-accent);font:600 12px/26px var(--font);gap:6px;white-space:nowrap;box-shadow:0 2px 8px rgba(0,0,0,.35)">${S.toEdge.label}<span style="font-size:14px">→</span></div>`);
    return;
  }
  if (!S.from || !S.to) return;
  const [a, b] = [{ x: S.from.x / Z, y: S.from.y / Z }, { x: S.to.x / Z, y: S.to.y / Z }];
  const dx = b.x - a.x, dy = b.y - a.y, len = Math.hypot(dx, dy);
  add(`<div class="path" style="left:${a.x}px;top:${a.y}px;width:${len}px;transform:rotate(${Math.atan2(dy, dx)}rad)"></div>`);
  for (const [p, t] of [[a, 'From here'], [b, 'To here']]) {
    add(`<div class="ring" style="left:${p.x}px;top:${p.y}px"></div>`);
    add(`<div class="mark" style="left:${p.x}px;top:${p.y - 44}px"><div class="chip">${t}</div><div class="notch"></div></div>`);
  }
}
// The guide's card: the same in every direction (it is the game's, built tonight), placed by each direction.
function guideCard(x, y, w, text, k, kicker = 'Your first line · 1 of 7') {
  return add(`<div class="guide pane" style="left:${x}px;top:${y}px;${w ? `width:${w}px` : ''}">
    ${icon('hint', 20, 'acc')}<div class="col grow"><div class="k">${kicker}</div><div class="s">${text}</div></div>
    ${k ? key(k) : ''}<span class="btn ghost">Show me</span><span class="btn ghost">Skip</span>${icon('close', 16, 't3')}</div>`);
}
function pointer(x, y, price, curve) {
  x /= Z; y /= Z;
  add(`<img class="cursor" src="../img/cursors/build.png" style="left:${x - 11}px;top:${y - 11}px" onerror="this.remove()">`);
  add(`<div class="ptr" style="left:${x + 18}px;top:${y + 18}px">${price}${curve ? `<span class="t2" style="font-weight:500"> · ${curve}</span>` : ''}</div>`);
}
function lineDiagram(width) {
  const L = LINE;
  let h = `<div class="ldiag" style="width:${typeof width === 'number' ? width + 'px' : width};color:${L.colour}"><div class="rule" style="background:${L.colour}"></div>`;
  for (const [n, p] of L.stops) h += `<div class="stop ${p === 0 ? 'first' : p === 100 ? 'last' : ''}" style="left:calc(10px + (100% - 20px) * ${p / 100})"><b></b><span>${n}</span></div>`;
  for (const [p, t, me] of L.trains) h += `<div class="train ${me ? 'me' : ''}" style="left:calc(10px + (100% - 20px) * ${p / 100})"><div class="tag">${t} ▸</div><div class="tri"></div></div>`;
  return h + '</div>';
}
function monthBars() {
  return `<div class="bars">${TRAIN.months.map((v, i) => `<i class="${v < 0 ? 'neg' : 'pos'} ${i === 11 ? 'now' : ''}" style="height:${Math.abs(v) / 12 * 100}%"></i>`).join('')}</div>`;
}
function liveView(w, h) {
  return `<div style="position:relative;width:${w}px;height:${h}px;border-radius:4px;overflow:hidden;background:url(img/live.jpg) center/cover">
    <div class="row" style="position:absolute;left:8px;bottom:8px;gap:6px"><span class="pill" style="background:rgba(12,15,20,.74)">${icon('running', 12)}&nbsp;${TRAIN.state}</span><span class="pill" style="background:rgba(12,15,20,.74)">${TRAIN.speed}</span></div></div>`;
}
// The county picture of the new game screens: the region's map from the generator.
const MAPS = [
  { name: 'Region', size: '32 km', note: 'Towns far apart: every kind of transport', img: 'img/map_region.jpg', on: true },
  { name: 'Marlvale', size: '4 km', note: 'Three towns and a river: a gentle start', img: 'img/map_marlvale.jpg' },
  { name: 'Sallowwold coast', size: '2 km', note: 'A river meets the sea: ports and ships', img: 'img/map_sallowwold.jpg' },
  { name: 'New county', size: 'any', note: 'Made from a number you choose', img: '' },
];
const ERAS = [['1850', 'Victorian and Edwardian'], ['1905', 'Victorian and Edwardian'], ['1920', 'Interwar'], ['1955', 'Cold war modern'], ['1995', 'Contemporary'], ['2030', 'Contemporary']];
