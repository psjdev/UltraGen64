{
const $ = id => document.getElementById(id), esc = t => String(t).replace(/[&<>"']/g, c => `&#${c.charCodeAt()};`), probe = document.body.appendChild(document.createElement('i')), css = n => { probe.style.color = `var(${n})`; return getComputedStyle(probe).color; };
const GROUPS = ['the rest of the emulator', '68000 code, translated', 'Z80 code, translated', 'translating', 'picture and video chip', 'sound'], ORDER = [1, 2, 3, 4, 5, 0], FIELD = 1562500;
const int = v => Math.round(v).toLocaleString('en-US'), num = v => v >= 100 || !v ? int(v) : v >= 9.95 ? v.toFixed(0) : v >= .95 ? v.toFixed(1) : v.toFixed(2), kb = v => v >= 102400 ? int(v / 1024) + ' KB' : (v / 1024).toFixed(1) + ' KB', part = v => (v * 100).toFixed(v < .0995 ? 1 : 0) + '%', addr = a => '$' + a.toString(16).padStart(6, '0');
let worker, state, history = [], feed = [], follow = 'hot68', tab = 'all', colour = 'who', game = 'GENBENCH60', shown = 0, shownAt = 0, colours = [], playing = false;

// ---- the parts of the page that build.py put in, packed ----
async function packed(id, text) {
  const raw = Uint8Array.from(atob($(id).textContent), c => c.charCodeAt(0)), r = new Response(new Blob([raw]).stream().pipeThrough(new DecompressionStream('gzip'))); return text ? r.text() : new Uint8Array(await r.arrayBuffer());
}
let bench; const send = (what, more) => worker.postMessage({ do: what, ...more });
async function begin() {
  const [code, wasm, rom, symbols, b] = await Promise.all([packed('d-worker', 1), packed('d-wasm'), packed('d-rom'), packed('d-symbols', 1), packed('d-bench')]); bench = b;
  worker = new Worker(URL.createObjectURL(new Blob([code], { type: 'text/javascript' }))); worker.onmessage = e => take(e.data); worker.onerror = e => say(e.message || 'The emulator could not start in this browser.'); send('start', { wasm, rom, symbols: JSON.parse(symbols) });
}
const say = t => { $('status').textContent = t; };
function load(bytes, name) { game = name; history = []; feed = []; $('feed').textContent = ''; say(''); playing = true; run(); send('auto', { auto: $('auto').checked }); send('load', { rom: bytes }); }
function run() { $('run').textContent = playing ? 'Pause' : 'Run'; $('run').disabled = false; }

function take(d) {
  if (d.error) { say(d.error); playing = false; run(); return; } if (d.ready) { load(bench, 'GENBENCH60'); return; }
  if (d.state) { state = d; history.push(...d.history); history.splice(0, Math.max(0, history.length - 600)); feed.unshift(...d.feed.reverse()); feed.length = Math.min(feed.length, 200); if (d.playing != playing) { playing = d.playing; run(); } say(d.hunting ? `Looking for a dropped frame, at frame ${int(d.frames)}…` : ''); draw(); return; }
  if (d.pic) { const c = $('tv'); if (c.width != d.w || c.height != d.h) c.width = d.w, c.height = d.h; c.getContext('2d').putImageData(new ImageData(new Uint8ClampedArray(d.pic.buffer), d.w, d.h), 0, 0); }
  shown++; if (d.sound && audio) hear(d.sound, d.rate);
}
// ---- sound ----
let audio = null, heard = 0;
function hear(s, rate) { if (rate < 4000) return; const n = s.length / 2, b = audio.createBuffer(2, n, rate); for (let c = 0; c < 2; c++) { const o = b.getChannelData(c); for (let i = 0; i < n; i++) o[i] = s[i * 2 + c]; } const q = audio.createBufferSource(); q.buffer = b; q.connect(audio.destination); if (heard < audio.currentTime + .01) heard = audio.currentTime + .08; q.start(heard); heard += n / rate; }

// ---- drawing ----
const frames = () => state.win.frames || 1, each = () => state.win.frames ? ' a frame' : ' so far', perFrame = v => v / frames();
let speed = 0;
function draw() {
  const s = state, w = s.win, now = performance.now(), n = frames(); if (now - shownAt > 900) { speed = shown * 1000 / (now - shownAt); shown = 0; shownAt = now; }
  colours = [0, 1, 2, 3, 4, 5].map(g => css('--g' + g)); const busy = w.busy / w.cycles, wait = (w.codeMiss * 48 + (w.dataMiss + w.dirty) * 40) / w.cycles;
  $('figures').innerHTML = [[s.playing && s.slow == 1 ? Math.round(speed) + ' of 60' : '–', 'frames a second in this browser'], [part(busy), 'of the N64 processor used'], [part(wait), 'spent waiting for memory after cache misses'], [int(perFrame(w.codeMiss)), 'code misses' + each()], [int(perFrame(w.dataMiss)), 'data misses' + each()], [int(s.dropped), 'dropped frames since the start']].map(([v, t]) => `<div><dt>${t}</dt><dd>${v}</dd></div>`).join('');
  drawTime(); drawNote(); drawList(); drawCode(); drawSizes(); drawCaches(); drawFeed();
}
$('legend').innerHTML = ORDER.map(g => `<span><i style="background:var(--g${g})"></i>${GROUPS[g]}</span>`).join('');
function fit(c, h) { const r = devicePixelRatio || 1, w = c.clientWidth; h ||= c.clientHeight; if (c.width != Math.round(w * r) || c.height != Math.round(h * r)) c.width = Math.round(w * r), c.height = Math.round(h * r); const x = c.getContext('2d'); x.setTransform(r, 0, 0, r, 0, 0); x.clearRect(0, 0, w, h); return [x, w, h]; }
let bars = { w: 5, list: [] };
function drawTime() {
  const [x, w, h] = fit($('time')), left = 40, step = 5, n = Math.floor((w - left) / step), list = history.slice(-n), top = 1.25, y = v => (h - 12) * (1 - v / top); bars = { left, step, list, n };
  x.font = "12px 'IBM Plex Sans',sans-serif"; x.fillStyle = css('--quiet'); x.strokeStyle = css('--rule'); x.textAlign = 'right'; for (const v of [0, .5, 1]) { x.fillText(v * 100 + '%', left - 7, y(v) + 4); x.beginPath(); x.moveTo(left, y(v) + .5); x.lineTo(w, y(v) + .5); x.stroke(); }
  list.forEach((f, i) => { let at = 0; const X = w - (list.length - i) * step; for (const g of ORDER) { const v = f.g[g] / f.length; x.fillStyle = colours[g]; const a = y(Math.min(top, at)), b = y(Math.min(top, at + v)); x.fillRect(X, b, step - 1, a - b); at += v; } if (f.dropped) { x.fillStyle = css('--hot'); x.fillRect(X - .5, h - 8, step, 8); } });
  x.strokeStyle = css('--ink'); x.lineWidth = 1.5; x.beginPath(); x.moveTo(left, y(1)); x.lineTo(w, y(1)); x.stroke(); x.lineWidth = 1;
}
function drawNote() {
  const n = state.note, e = $('note'); e.hidden = !n || state.playing; if (e.hidden) return; const what = x => `<b>${esc(x[2] || x[1])}</b>`;
  e.innerHTML = n.kind == 'dropped' ? `Stopped at a dropped frame, number ${int(state.frames)}. All numbers below are of this one frame, in which the N64 wasn't done in time.` : n.kind == 'frame' ? `Frame ${int(state.frames)}. All numbers below are of this one frame.`
    : `${n.kind == 'code' ? 'Code' : 'Data'} miss in place ${n.place}: ${n.kind == 'code' ? '' : what([0, n.by[1]]) + ' needs '}<b>${esc(n.now[2])}</b> at ${addr(n.now[0])}${n.was ? `, which throws out <b>${esc(n.was[2])}</b> from ${addr(n.was[0])}` : ', and the place was empty'}.`;
}
const same = (a, b) => a && b && a.kind == b.kind && (a.pc ?? a.name) == (b.pc ?? b.name);
function drawList() {
  const s = state, f = $('find').value.trim().toLowerCase().replace(/^\$/, ''), by = $('sort').value, all = [...s.functions.map(x => ({ ...x, tab: '0', name: x.name, view: { kind: 'function', name: x.name } })), ...s.stretches.map(x => ({ ...x, tab: '1', name: '68000 ' + addr(x.pc & ~1), view: { kind: '68000', pc: x.pc } })), ...s.z80.map(x => ({ ...x, tab: '2', name: 'Z80 $' + x.pc.toString(16).padStart(4, '0'), view: { kind: 'z80', pc: x.pc } }))].filter(x => (tab == 'all' || x.tab == tab) && (!f || x.name.toLowerCase().includes(f))).sort((a, b) => b[by] - a[by]).slice(0, 80);
  const most = Math.max(1, ...all.map(x => x[by])), e = $('list'), was = e.scrollTop; items = all;
  e.innerHTML = all.map((x, i) => `<button class="row${same(x.view, s.view) ? ' on' : ''}" data-i="${i}"><i class="dot" style="background:var(--g${x.g})"></i><b>${esc(x.name)}</b><em>${by == 'cycles' ? part(x.cycles / s.win.cycles) : by == 'ran' || by == 'size' ? kb(x[by]) : num(perFrame(x[by]))}</em><i class="meter"><i style="width:${x[by] / most * 100}%;background:var(--g${x.g})"></i></i><span>${int(perFrame(x.cycles))} cycles, ${num(perFrame(x.codeMiss))} code and ${num(perFrame(x.dataMiss))} data misses${each()}</span></button>`).join('') || '<p class="quiet">Nothing here ran in this time.</p>'; e.scrollTop = was;
}
let items = [], built = '', cells = [];
function drawCode() {
  const v = state.view, e = $('listing'); if (!v || v.missing || !v.rows.length) { $('title').innerHTML = `<span class="quiet">${v?.missing ? 'This stretch is not translated at the moment.' : 'Choose something on the left.'}</span>`; e.textContent = built = ''; return; }
  const code = v.rows.filter(r => typeof r[0] == 'number'), cycles = code.reduce((t, r) => t + r[3], 0), ran = code.filter(r => r[2]).length, name = v.kind == 'function' ? v.name : v.kind == 'z80' ? 'Z80 $' + v.pc.toString(16).padStart(4, '0') : '68000 ' + addr(v.pc & ~1), sum = k => code.reduce((t, r) => t + r[k], 0);
  $('title').innerHTML = `<b>${esc(name)}</b><span class="quiet">${v.file ? 'in ' + esc(v.file) + ', ' : ''}${part(cycles / state.win.cycles)} of the time, entered ${num(perFrame(code[0]?.[2] || 0))} times${each()}, ${ran} of ${code.length} instructions ran, ${num(perFrame(sum(4)))} code and ${num(perFrame(sum(5)))} data misses${each()}</span>`;
  // groups: a 68000 instruction and what was made of it
  const groups = []; let g = null; for (const r of v.rows) { if (typeof r[0] == 'string') groups.push(g = { src: r, rows: [] }); else { if (!g) groups.push(g = { src: null, rows: [] }); g.rows.push(r); } }
  let html = `<table><thead><tr>${v.kind == 'function' ? '' : `<th>${v.kind == 'z80' ? 'Z80' : '68000'}</th>`}<th>N64 address</th><th>N64 instruction</th><th class="num">cycles${each()}</th><th class="num">runs${each()}</th><th class="num">code misses</th><th class="num">data misses</th></tr></thead><tbody>`; cells = [];
  const line = (r, first, left) => { cells.push(r); return `<tr class="${first ? 'first ' : ''}" >${left}<td>${r[0].toString(16)}</td><td>${esc(r[1])}</td><td class="num"></td><td class="num"></td><td class="num"></td><td class="num"></td></tr>`; };
  for (const g of groups) {
    const rows = []; for (let i = 0; i < g.rows.length;) { let k = i; while (k < g.rows.length && !g.rows[k][2]) k++; if (v.kind == 'function' && k - i > 4) { rows.push(k - i); i = k; } else rows.push(g.rows[i++]); }
    const span = Math.max(1, rows.length), src = v.kind == 'function' ? '' : v.kind == 'z80' ? `<td class="src" rowspan="${span}"><pre>${v.source.map(([a, t]) => `<small>${a}</small>  ${esc(t)}`).join('\n')}</pre><small>Which N64 instruction belongs to which of these isn't noted by the Z80 translator.</small></td>` : `<td class="src" rowspan="${span}">${g.src[0] ? `<b>${esc(g.src[1])}</b><small>${g.src[0]}${g.src[2] ? ', ' + g.src[2] + ' clocks' : ''}</small>` : `<small>${g.src?.[1] || ''}</small>`}</td>`;
    if (!rows.length) html += `<tr class="first">${src}<td colspan="6" class="quiet">nothing of its own</td></tr>`; rows.forEach((r, i) => { html += typeof r == 'number' ? `<tr class="gap${i ? '' : ' first'}">${i ? '' : src}<td colspan="6">${r} instructions that didn't run</td></tr>` : line(r, !i, i ? '' : src); });
  }
  if (html != built) { const keep = built.slice(0, 40) == html.slice(0, 40) && e.dataset.of == name ? e.scrollTop : 0; built = html; e.dataset.of = name; e.innerHTML = html + '</tbody></table>'; e.scrollTop = keep; }
  const most = Math.max(1, ...code.map(r => r[3])), tr = [...e.querySelectorAll('tbody tr:not(.gap)')].filter(t => t.children.length > 5), hot = css('--hot'), set = (c, t) => { if (c.textContent != t) c.textContent = t; };
  tr.forEach((t, i) => { const r = cells[i], c = t.children, k = c.length - 4; if (!r) return; t.classList.toggle('cold', !r[2]); t.classList.toggle('here', !state.playing && r[0] == v.now); const a = r[3] / most; c[k - 1].style.background = c[k].style.background = r[2] ? `color-mix(in srgb,${hot} ${Math.round(4 + 56 * a)}%,transparent)` : ''; set(c[k], r[2] ? num(perFrame(r[3])) : ''); set(c[k + 1], r[2] ? num(perFrame(r[2])) : 'cold'); for (const j of [4, 5]) { set(c[k + j - 2], r[j] ? num(perFrame(r[j])) : ''); c[k + j - 2].classList.toggle('miss', !!r[j]); } });
  if (follow == 'now' && !state.playing) e.querySelector('.here')?.scrollIntoView({ block: 'nearest' });
}
function drawSizes() {
  const t = state.totals, z = state.z80.reduce((s, x) => s + x.ran, 0), all = t.translatedRan + t.textRan + z, bar = (name, ran, of, g, text) => `<div><b>${name}</b><div class="track"><i style="width:${Math.min(100, ran / of * 100)}%;background:var(--g${g})"></i></div><span>${text}</span></div>`;
  $('sizes').innerHTML = `<p>${kb(all)} of different code ran in this time, ${num(all / 16384)} times what the code cache holds.</p>` + bar('68000, translated', t.translatedRan, t.translated, 1, `${kb(t.translatedRan)} ran of ${kb(t.translated)} translated, ${int(t.ran)} of ${int(t.stretches)} stretches`) + bar('Z80, translated', z, state.z80.reduce((s, x) => s + x.size, 1), 2, `${kb(z)} ran, ${t.z80ran} of ${t.z80} stretches`) + bar('The emulator itself', t.textRan, t.text, 0, `${kb(t.textRan)} ran of ${kb(t.text)}`);
}
const mixed = (v, most) => !v ? css('--none') : `color-mix(in oklab,${css('--g1')} ${Math.round(12 + 88 * Math.sqrt(v / most))}%,${css('--panel')})`;
let grids = {};
function drawCaches() {
  for (const [id, c, n] of [['ic', state.code, 0], ['dc', state.data, 1]]) {
    const e = $(id), cols = 32, w = e.clientWidth, cell = w / cols, h = cell * 16 * .72, [x] = (e.style.height = h + 'px', fit(e, h)), most = Math.max(1, ...(colour == 'hit' ? c.hits : c.miss)), H = h / 16; grids[id] = { cell, H, c };
    for (let i = 0; i < 512; i++) { const p = c.places[i], X = i % cols * cell, Y = (i >> 5) * H; x.fillStyle = colour == 'who' ? p[4] === undefined || p[1] == 'empty' ? css('--none') : colours[p[0]] : mixed(colour == 'hit' ? c.hits[i] : c.miss[i], most); x.fillRect(X, Y, cell - 1.5, H - 1.5); if (n && p[4]) { x.fillStyle = css('--ink'); x.beginPath(); x.moveTo(X + cell - 1.5, Y); x.lineTo(X + cell - 8, Y); x.lineTo(X + cell - 1.5, Y + 6.5); x.fill(); } }
    const m = state.note; if (!state.playing && m && m.kind == (n ? 'data' : 'code')) { x.strokeStyle = css('--hot'); x.lineWidth = 3; x.strokeRect(m.place % cols * cell, (m.place >> 5) * H, cell - 1.5, H - 1.5); }
    $('f' + n).innerHTML = `<table><thead><tr><th>comes in</th><th>is thrown out</th><th class="num">${each()}</th><th class="num">places</th></tr></thead><tbody>${state.fights[n].map(f => `<tr>${[f.a, f.b].map(o => `<td><i class="dot" style="background:var(--g${o[0]})"></i>${esc(o[1])}</td>`).join('')}<td class="num">${num(perFrame(f.count))}</td><td class="num">${f.places}</td></tr>`).join('')}</tbody></table>`;
  }
  for (const [k, e] of [...document.querySelectorAll('.ramp')].entries()) { const c = k ? state.data : state.code; e.innerHTML = colour == 'who' ? ORDER.map(g => `<span><i style="background:var(--g${g})"></i>${k ? ['the emulator\'s own', 'the game\'s memory', 'Z80', 'translators', 'picture', 'sound'][g] : GROUPS[g]}</span>`).join('') : `<span><i style="background:var(--none)"></i>none</span><span><i style="background:var(--g1)"></i>most: ${num(perFrame(Math.max(0, ...(colour == 'hit' ? c.hits : c.miss))))} ${colour == 'hit' ? 'hits' : 'misses'}${each()} in one place</span>`; }
}
function drawFeed() {
  $('feed').innerHTML = feed.length ? `<table><thead><tr><th>frame</th><th>stretch</th><th class="num">instructions</th><th class="num">cycles it cost</th><th class="num">of a frame</th></tr></thead><tbody>${feed.slice(0, 60).map((f, i) => `<tr><td>${int(f.frame)}</td><td><i class="dot" style="background:var(--g${f.z80 ? 2 : 1})"></i><a href="#" data-i="${i}">${f.z80 ? 'Z80 $' + (f.pc & 65535).toString(16).padStart(4, '0') : '68000 ' + addr(f.pc & ~1)}</a></td><td class="num">${f.len || ''}</td><td class="num">${int(f.took)}</td><td class="num">${part(f.took / FIELD)}</td></tr>`).join('')}</tbody></table>` : '<p class="quiet">Nothing yet.</p>';
}

// ---- hands ----
const pin = view => { follow = 'pin'; segs(); send('view', { view }); };
function segs() { for (const [id, v] of [['follow', follow], ['tabs', tab]]) for (const b of $(id).children) b.classList.toggle('on', b.dataset.v == v), b.setAttribute('aria-pressed', b.dataset.v == v); for (const b of document.querySelectorAll('.colour button')) b.classList.toggle('on', b.dataset.v == colour), b.setAttribute('aria-pressed', b.dataset.v == colour); }
$('follow').onclick = e => { const v = e.target.dataset.v; if (!v) return; follow = v; segs(); if (v == 'pin') { if (state?.view) send('view', { view: { kind: state.view.kind, pc: state.view.pc, name: state.view.name } }); } else send('view', { view: { kind: v } }); };
$('tabs').onclick = e => { if (e.target.dataset.v) { tab = e.target.dataset.v; segs(); state && drawList(); } }; document.querySelector('.colour').onclick = e => { if (e.target.dataset.v) { colour = e.target.dataset.v; segs(); state && drawCaches(); } };
$('sort').onchange = $('find').oninput = () => state && drawList();
let down = null; $('list').onpointerdown = e => { const b = e.target.closest('.row'); down = b && items[b.dataset.i]?.view; }; $('list').onclick = e => { const b = e.target.closest('.row'), v = e.detail && down || b && items[b.dataset.i]?.view; if (v) pin(v); };       // (the list may change between the two)
$('feed').onclick = e => { const f = feed[e.target.dataset.i]; if (f) { e.preventDefault(); pin(f.z80 ? { kind: 'z80', pc: f.pc & 65535 } : { kind: '68000', pc: f.pc }); } };
$('run').onclick = () => { playing = !playing; run(); send(playing ? 'play' : 'pause'); }; $('slow').onchange = e => send('slow', { slow: +e.target.value }); $('span').onchange = e => send('span', { span: +e.target.value });
$('frame').onclick = () => send('frame'); $('codemiss').onclick = () => send('miss', { code: 1 }); $('datamiss').onclick = () => send('miss', { code: 0 }); $('drop').onclick = () => send('drop');
$('auto').onchange = e => send('auto', { auto: e.target.checked }); $('sound').onchange = e => { if (e.target.checked) { audio = new AudioContext(); heard = 0; } else { audio?.close(); audio = null; } };
$('open').onclick = () => $('file').click(); $('bench').onclick = () => bench && load(bench, 'GENBENCH60'); const file = async f => { if (!f || !worker) return; if (f.size < 512 || f.size > 8 << 20) return say('This is no Genesis game: .bin, .gen, .md or .smd files work, zip files have to be unpacked.'); const b = new Uint8Array(await f.arrayBuffer()); if (b[0] == 0x50 && b[1] == 0x4b) return say('This is a zip file. Unpack it first, then open the game inside.'); load(b, f.name); };
$('file').onchange = e => { file(e.target.files[0]); e.target.value = ''; }; addEventListener('dragover', e => e.preventDefault()); addEventListener('drop', e => { e.preventDefault(); file(e.dataTransfer.files[0]); });
const KEYS = { ArrowUp: 27, ArrowDown: 26, ArrowLeft: 25, ArrowRight: 24, a: 30, s: 31, d: 18, q: 17, w: 19, e: 16, Enter: 28 }; let keys = 0, pad = 0;
const hold = () => worker && send('pad', { pad: (keys | pad) >>> 0 }), key = on => e => { const b = KEYS[e.key.length == 1 ? e.key.toLowerCase() : e.key]; if (b === undefined || e.ctrlKey || e.metaKey || /^(INPUT|SELECT)$/.test(e.target.tagName) && e.target.type != 'checkbox' || e.key == 'Enter' && e.target.closest('button,a')) return; e.preventDefault(); if (on && $('auto').checked) { $('auto').checked = false; send('auto', { auto: false }); } keys = on ? keys | 1 << b : keys & ~(1 << b); hold(); };
addEventListener('keydown', key(1)); addEventListener('keyup', key(0)); addEventListener('blur', () => { keys = 0; hold(); });
setInterval(() => { const g = [...navigator.getGamepads?.() || []].find(Boolean); if (!g) return; const b = i => g.buttons[i]?.pressed, x = g.axes[0] || 0, y = g.axes[1] || 0, p = (b(12) || y < -.5 ? 1 << 27 : 0) | (b(13) || y > .5 ? 1 << 26 : 0) | (b(14) || x < -.5 ? 1 << 25 : 0) | (b(15) || x > .5 ? 1 << 24 : 0) | (b(9) ? 1 << 28 : 0) | (b(2) ? 1 << 30 : 0) | (b(0) ? 1 << 31 : 0) | (b(1) ? 1 << 18 : 0); if (p != pad) { pad = p; if (p && $('auto').checked) { $('auto').checked = false; send('auto', { auto: false }); } hold(); } }, 16);
const tip = (e, t) => { const b = $('tip'); b.hidden = !t; if (!t) return; b.textContent = t; const r = b.getBoundingClientRect(); b.style.left = Math.max(6, Math.min(innerWidth - r.width - 6, e.clientX + 14)) + 'px'; b.style.top = (e.clientY + 16 + r.height > innerHeight ? e.clientY - r.height - 12 : e.clientY + 16) + 'px'; };
const placeAt = (id, e) => { const g = grids[id]; return g && Math.min(511, Math.floor(e.offsetX / g.cell) + 32 * Math.min(15, Math.floor(e.offsetY / g.H))); };
for (const id of ['ic', 'dc']) {
  $(id).onpointermove = e => { const i = placeAt(id, e), c = grids[id]?.c; if (!c) return; const p = c.places[i]; tip(e, `Place ${i}: ${p[1]}${p[3] ? '\nfrom ' + addr(p[3]) : ''}\n${num(perFrame(c.hits[i]))} hits and ${num(perFrame(c.miss[i]))} misses${each()}${c.flush?.[i] ? `, ${num(perFrame(c.flush[i]))} flushes` : ''}${p[4] ? '\nchanged, not yet written back' : ''}`); };
  $(id).onpointerleave = () => tip(); $(id).onclick = e => { const v = grids[id]?.c.places[placeAt(id, e)]?.[2]; if (v) { pin(v); } };
}
$('time').onpointermove = e => { const w = e.target.clientWidth, i = bars.list.length - Math.ceil((w - e.offsetX) / bars.step), f = bars.list[i]; tip(e, f && `Frame ${int(f.frame)}${f.dropped ? ', dropped' : ''}: ${part(f.g.reduce((a, b) => a + b) / f.length)} used\n` + ORDER.map(g => `${part(f.g[g] / f.length)} ${GROUPS[g]}`).join('\n')); }; $('time').onpointerleave = () => tip();
addEventListener('resize', () => state && draw()); segs(); begin().catch(e => say('This browser could not start the emulator: ' + e.message));
}
