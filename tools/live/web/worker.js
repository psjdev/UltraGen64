// Runs ares and sums up what it notes; the page (page.js) shows it. Addresses are physical ones in the N64's memory.
let m, S, rom, md, frames = 0, playing = false, slow = 1, span = 15, auto = false, hunt = '', view = { kind: 'hot68' }, held = 0, looking = 0, ready = false, lastPub = 0;
const PHYS = 0x7fffff, FIELD = 1562500, u32 = () => m.HEAPU32, sym = {}, enc = [];
let ranges, nr, sums, cycleSums, was, code = { from: 0, to: 0 }, zcode = { from: 0, to: 0 }, win, history = [], feed = [], scratch, events = null, lastDrop = 0, note = null;
const peek = a => m._live_peek(a) >>> 0, ptr = a => peek(a) & PHYS;
function words(a, n) { if (n > 200000) n = 200000; m._live_copy(a, scratch, n); return u32().slice(scratch >>> 2, (scratch >>> 2) + n); }

async function start(o) {
  m = await Ares({ wasmBinary: o.wasm, locateFile: f => f, print() {}, printErr() {} }); S = o.symbols; rom = o.rom; Object.assign(sym, S.names); for (const s of S.code) sym[s[2]] ??= s[0];
  scratch = m._live_alloc(800000) >>> 0; ranges = m._live_alloc(65536 * 8) >>> 0; sums = m._live_alloc(65536 * 20) >>> 0; cycleSums = m._live_alloc(8192) >>> 0; was = new Float64Array(S.code.length + 2);
  for (const k of ['repeats', 'blocks', 'nblocks', 'marks', 'nmarks', 'parts', 'nparts', 'here', 'code_base', 'code_end', 'jit_ram', 'z_blk', 'z_nblk', 'z_base', 'z_end', 'z80_ram', 'vram']) if (!(k in sym)) throw new Error('The emulator has no ' + k);
}
// A cartridge as a flash cart's menu would lay it out: the emulator, and the game 2 MB behind it (pack.py says the same).
function load(file) {
  let g = file; if (g.length % 16384 == 512 && g[8] == 0xaa && g[9] == 0xbb) { const o = new Uint8Array(g.length - 512); for (let i = 512; i < g.length; i += 16384) for (let k = 0; k < 8192; k++) o[i - 512 + k * 2] = g[i + 8192 + k], o[i - 511 + k * 2] = g[i + k]; g = o; }
  md = g; const size = Math.max(0x600000, 0x200000 + g.length), p = m._live_alloc(size) >>> 0; m.HEAPU8.fill(0, p, p + size); m.HEAPU8.set(rom, p); m.HEAPU8.set(g, p + 0x200000);
  if (!m._live_load(p, size, 0)) throw new Error('The cartridge did not start'); m._free?.(p);
  m._live_mark(sym.compile, 1); m._live_mark(sym.z_translate, 2); frames = lastDrop = 0; frameAt = time(); code = { from: 0, to: 0 }; zcode = { from: 0, to: 0 }; history = []; feed = []; note = null; ready = true; setRanges(); clear();
}
function setRanges() { const r = ranges >>> 2; nr = 0; const add = (a, b) => { u32()[r + nr * 2] = a >>> 2; u32()[r + nr++ * 2 + 1] = b >>> 2; }; for (const f of S.code) add(f[0], f[0] + f[1]); add(code.from, code.to); add(zcode.from, zcode.to); }
function clear() {
  winAt = time(); setRanges(); m._live_clear(ranges, nr); was.fill(0); pairs.n = 0; pairs.key.fill(0); pairs.count.fill(0);
  win = { frames: 0, codeMiss: 0, dataMiss: 0, dirty: 0, dropped: 0, wrote: 0, flushed: 0, code: new Uint32Array(512), data: new Uint32Array(512), codeFlush: new Uint32Array(512) };
}
// who took whose place: a small hash table, as there are half a million of them a second
const pairs = { n: 0, key: new Float64Array(1 << 17), count: new Uint32Array(1 << 17) };
function pair(kind, now, was) {
  const key = (kind * 0x80000 + (now >>> 4)) * 0x80000 + (was >>> 4) + 1; let h = (Math.imul(now >>> 4, 0x9e3779b1) ^ Math.imul(was >>> 4, 0x85ebca6b)) >>> 15;
  for (let k = 0; k < 64; k++, h = h + 1 & 0x1ffff) { if (pairs.key[h] === key) { pairs.count[h]++; return; } if (!pairs.key[h]) { if (pairs.n > 100000) return; pairs.n++; pairs.key[h] = key; pairs.count[h] = 1; return; } }
}
function takeEvents() {
  const n = Math.min(m._live_at(8) >>> 0, 1 << 17), e = m._live_at(7) >>> 2, H = u32();
  for (let i = e, end = e + n * 4; i < end; i += 4) {
    const what = H[i + 3], kind = what & 7, place = what >>> 3 & 511, was = H[i + 1];
    if (kind == 0) { win.codeMiss++; win.code[place]++; if (was != 0xffffffff) pair(0, H[i], was); }
    else if (kind < 3) { win.dataMiss++; win.data[place]++; if (kind == 2) win.dirty++; if (was != 0xffffffff) pair(1, H[i], was); }
    else if (kind == 3) { win.flushed++; win.codeFlush[place]++; } else win.wrote++;
  }
  events = n ? H.slice(e + (n - 1) * 4, e + n * 4) : null;
  const c = Math.min(m._live_at(18), 1024), at = m._live_at(17) >>> 2;
  for (let i = 0; i < c; i++) { const [, took, which, asked, got] = u32().subarray(at + i * 5, at + i * 5 + 5); feed.push({ frame: frames, z80: which == 2, pc: asked & 0xffffff, took, got: got & PHYS, len: which == 1 && got ? peek((got & PHYS) + 20) >>> 20 : 0 }); }
  if (feed.length > 400) feed.splice(0, feed.length - 400);
}
function slice(cycles, misses) { const over = m._live_run(Math.round(cycles), misses); takeEvents(); return over; }
const time = () => m._live_at(21) >>> 0; let frameAt = 0, winAt = 0;
function endFrame() {
  frames++; win.frames++; const base = ptr(sym.code_base), end = ptr(sym.code_end), zb = ptr(sym.z_base), ze = ptr(sym.z_end);
  if (base != code.from || end != code.to || zb != zcode.from || ze != zcode.to) { code = { from: base, to: end }; zcode = { from: zb, to: ze }; setRanges(); }
  m._live_cycles(ranges, nr, cycleSums); const c = u32().subarray(cycleSums >>> 2, (cycleSums >>> 2) + nr), g = [0, 0, 0, 0, 0, 0];
  for (let i = 0; i < nr; i++) { const d = c[i] - was[i]; was[i] = c[i]; g[i == nr - 2 ? 1 : i == nr - 1 ? 2 : S.code[i][3]] += d; }
  const now = time(), length = now - frameAt >>> 0; frameAt = now;
  const drops = peek(sym.repeats), dropped = Math.max(0, drops - lastDrop); lastDrop = drops; win.dropped += dropped;
  history.push({ frame: frames, g, length, dropped }); if (history.length > 400) history.shift();
  const wh = m._live_picture() >>> 0, w = wh & 65535, h = wh >>> 16, a = m._live_picture_at() >>> 0, pic = w ? m.HEAPU8.slice(a, a + w * h * 4) : null, n = m._live_at(13), s = m._live_at(12) >>> 2;
  const sound = slow == 1 && playing && n ? m.HEAPF32.slice(s, s + n * 2) : null; postMessage({ frame: frames, pic, w, h, sound, rate: m._live_at(19) }, [pic?.buffer, sound?.buffer].filter(Boolean)); return dropped;
}

// ---- what lies where ----
let map = { starts: [], blocks: [], z: [], thunks: [] };
function look() {
  const n = peek(sym.nparts), P = n && n < 10 ? words(sym.parts, n * 16) : [], here = peek(sym.here), nb = peek(sym.nblocks), at = ptr(sym.blocks), list = [], thunks = [];
  if (n && n < 10) for (let p = 0; p < n; p++) {
    const first = P[p * 16 + 2], end = p == here ? nb : P[p * 16 + 3], lo = (p == here ? ptr(sym.thunk_lo) : P[p * 16 + 10] & PHYS), top = P[p * 16 + 1] & PHYS; thunks.push([lo, top]); if (end <= first || end - first > 24000) continue;
    const B = words(at + first * 32, (end - first) * 8), last = p == here ? peek(sym.nmarks) : P[p * 16 + 5];
    for (let i = 0; i < end - first; i++) list.push({ pc: B[i * 8] & 0xffffff, at: B[i * 8 + 1] & PHYS, mark: B[i * 8 + 4], n: (i + 1 < end - first ? B[i * 8 + 12] : last) - B[i * 8 + 4], len: B[i * 8 + 5] >>> 20, gone: B[i * 8 + 5] & 1, top: lo });
  }
  list.sort((a, b) => a.at - b.at); for (let i = 0; i < list.length; i++) list[i].end = Math.min(i + 1 < list.length ? Math.max(list[i + 1].at, list[i].at) : list[i].top, Math.max(list[i].top, list[i].at));
  const zn = Math.min(peek(sym.z_nblk), 1500), Z = zn ? words(sym.z_blk, zn * 4) : [], z = []; for (let i = 0; i < zn; i++) z.push({ lo: Z[i * 4] >>> 16, hi: Z[i * 4] & 65535, at: Z[i * 4 + 1] & PHYS });
  z.sort((a, b) => a.at - b.at); z.forEach((b, i) => b.end = i + 1 < z.length ? z[i + 1].at : Math.min(b.at + 4096, zcode.to));
  const heap = [], put = (name, size, text, g) => { if (sym[name] === undefined) return; const a = ptr(sym[name]); if (a) heap.push([a, size, text, g]); };
  put('jit_ram', 65536, "the game's RAM", 1); put('vram', 65536, 'video memory', 4); put('jit_rom', md.length, 'the cartridge', 1); put('blocks', nb * 32, 'list of stretches', 3); put('link_pool', 4 * peek(sym.link_room || 0) * 32, 'links between stretches', 3); { const k = ptr(sym.marks), used = peek(sym.nmarks) * 4; if (k) heap.push([k - used, used + 4, 'notes on the stretches', 3]); } put('insides', 8192, 'insides', 3); put('reach', 16384, 'reach', 3);
  for (const [i, k] of [[0, 'pix'], [1, 'pix']]) { const a = ptr(sym[k] + i * 4); if (a) heap.push([a, 320 * 240, 'picture, colour numbers', 4]); } for (let i = 0; i < 3; i++) { const a = ptr(sym.fbs + i * 4); if (a) heap.push([a, 153600, 'picture', 4]); }
  // memory that was asked for has no name: it goes by the variable that points to it
  const bss = Math.max(...S.data.slice(-20).map(d => d[0] + d[1])), via = []; for (const d of S.data) if (d[1] <= 64 && d[0] >= 0x80000) { const W = words(d[0], d[1] >> 2); for (const v of W) if (v >>> 30 == 2 && (v & 0x1fffffff) >= bss && (v & 0x1fffffff) < 0x7f0000) via.push([v & PHYS, d]); }
  via.sort((a, b) => a[0] - b[0]); map = { blocks: list, z, thunks, heap, via };
}
const find = (l, a, at) => { let lo = 0, hi = l.length; while (lo < hi) { const k = lo + hi >> 1; at(l[k]) <= a ? lo = k + 1 : hi = k; } return lo - 1; };
const hexa = v => '$' + v.toString(16).padStart(6, '0'), hex4 = v => '$' + v.toString(16).padStart(4, '0');
function who(a) {     // [group, name, what to show when it is clicked]
  if (a >= code.from && a < code.to) { for (const [lo, top] of map.thunks) if (a >= lo && a < top) return [1, '68000 memory accesses', null]; const b = map.blocks[find(map.blocks, a + 31, b => b.at)]; return b && b.end + 32 > a ? [1, '68000 ' + hexa(b.pc & ~1), { kind: '68000', pc: b.pc }] : [1, '68000, not in use', null]; }
  if (a >= zcode.from && a < zcode.to) { const b = map.z[find(map.z, a + 31, b => b.at)]; return b ? [2, 'Z80 ' + hex4(b.lo), { kind: 'z80', pc: b.lo }] : [2, 'Z80', null]; }
  const i = find(S.code, a, f => f[0]), f = S.code[i]; if (f && a < f[0] + f[1] + 31 && a < 0x74000) return [f[3], f[2], { kind: 'function', name: f[2] }];
  return whoData(a, 1);
}
function whoData(a, asked) {
  for (const [at, size, name, g] of map.heap || []) if (a >= at && a < at + size) return [g, name, null];
  if (!asked) if (a >= code.from && a < code.to || a >= zcode.from && a < zcode.to || a < 0x74000) return who(a);
  const s = S.data[find(S.data, a + 15, f => f[0])]; if (s && a < s[0] + s[1]) return [s[2].startsWith('z80_ram') || s[2] == 'z_mem' ? 2 : s[3], s[4] ? `${s[2]} (${s[4]})` : s[2], null];
  if (a > 0x7f0000) return [0, 'stack', null]; const p = map.via?.[find(map.via, a + 15, v => v[0])]?.[1];
  return p && a - 0x100000 < 0x700000 ? [p[3], `memory of ${p[2]} (${p[4]})`, null] : [0, 'other memory', null];
}
const byte68 = a => { a &= 0xffffff; if (a >= 0xe00000) { const w = peek(ptr(sym.jit_ram) + (a & 0xfffc)); return w >>> 24 - (a & 3) * 8 & 255; } return md[a] ?? 0; }, word68 = a => byte68(a) << 8 | byte68(a + 1);
const byteZ = a => a < 0x4000 ? peek(sym.z80_ram + (a & 0x1ffc)) >>> 24 - (a & 3) * 8 & 255 : 0;

function publish() {
  look(); lastPub = performance.now(); const nf = S.code.length, r = ranges >>> 2, H = u32(), all = [...S.code.map(f => [f[0], f[0] + f[1]]), [code.from, code.to], [zcode.from, zcode.to], ...map.blocks.map(b => [b.at, b.end]), ...map.z.map(b => [b.at, b.end])].slice(0, 65536);
  all.forEach(([a, b], i) => { H[r + i * 2] = a >>> 2; H[r + i * 2 + 1] = b >>> 2; }); m._live_sums(ranges, all.length, sums); const T = u32().slice(sums >>> 2, (sums >>> 2) + all.length * 5), row = i => T.subarray(i * 5, i * 5 + 5); setRanges();
  const functions = [], pack = (i, o) => { const [cycles, runs, codeMiss, dataMiss, ran] = row(i); return { ...o, cycles, runs, codeMiss, dataMiss, ran: ran * 4 }; };
  for (let i = 0; i < nf; i++) if (row(i)[1]) functions.push(pack(i, { name: S.code[i][2], g: S.code[i][3], file: S.code[i][4], size: S.code[i][1] }));
  const R = m._live_at(1) >>> 2, stretches = [], old = new Map(); let ranBlocks = 0;
  map.blocks.forEach((b, k) => { if (row(nf + 2 + k)[1]) { ranBlocks++; stretches.push(pack(nf + 2 + k, { pc: b.pc, at: b.at, n: b.n, size: b.end - b.at, entered: u32()[R + (b.at >>> 2)], g: 1 })); } });
  const z = []; map.z.forEach((b, k) => { const i = nf + 2 + map.blocks.length + k; if (row(i)[1]) z.push(pack(i, { pc: b.lo, hi: b.hi, at: b.at, size: b.end - b.at, entered: u32()[R + (b.at >>> 2)], g: 2 })); });
  stretches.sort((a, b) => b.cycles - a.cycles); z.sort((a, b) => b.cycles - a.cycles); functions.sort((a, b) => b.cycles - a.cycles);
  const tags = k => { const a = m._live_at(k) >>> 2; return u32().slice(a, a + 512); }, ic = tags(10), dc = tags(11), hitsAt = k => { const a = m._live_at(k) >>> 2; return u32().slice(a, a + 512); };
  const places = (t, who) => Array.from(t, a => a == 0xffffffff ? [0, 'empty', null, 0, 0] : [...who(a & ~1), a & ~15, a & 1]);
  const fights = [new Map(), new Map()]; for (let h = 0; h < pairs.key.length; h++) if (pairs.key[h]) {
    const key = pairs.key[h] - 1, w = key % 0x80000 * 16, top = Math.floor(key / 0x80000), kind = Math.floor(top / 0x80000), now = top % 0x80000 * 16, a = kind ? whoData(now) : who(now), b = kind ? whoData(w) : who(w), id = a[1] + '\n' + b[1];
    let f = fights[kind].get(id); if (!f) fights[kind].set(id, f = { a, b, count: 0, places: new Set() }); f.count += pairs.count[h]; f.places.add(kind ? now >>> 4 & 511 : now >>> 5 & 511);
  }
  const top = f => [...f.values()].sort((a, b) => b.count - a.count).slice(0, 60).map(f => ({ ...f, places: f.places.size }));
  let used = 0; for (const b of map.blocks) if (!b.gone) used += b.end - b.at < 4096 ? b.end - b.at : 0;
  const pc = m._live_at(20) >>> 0; postMessage({
    state: true, frames, playing, slow, hunting: hunt, span, pc, pcWho: who(pc), note, dropped: lastDrop, win: { ...win, cycles: Math.max(1, time() - winAt >>> 0), busy: all.slice(0, nf + 2).reduce((t, _, i) => t + row(i)[0], 0) },
    functions, stretches: stretches.slice(0, 300), z80: z.slice(0, 200), totals: { stretches: map.blocks.length, ran: ranBlocks, translated: used, translatedRan: row(nf)[4] * 4, z80: map.z.length, z80ran: z.length, text: S.code.reduce((s, f) => s + f[1], 0), textRan: functions.reduce((s, f) => s + f.ran, 0) },
    code: { places: places(ic, who), hits: hitsAt(5), miss: win.code, flush: win.codeFlush }, data: { places: places(dc, whoData), hits: hitsAt(6), miss: win.data }, fights: fights.map(top),
    history: history.splice(0), feed: feed.splice(0), view: showCode(pc, stretches, z, functions, ic)
  });
}

// ---- the code that is looked at ----
const names = new Map();
function n64(a, w) {
  const op = w >>> 26; if (op == 2 || op == 3) { const to = (w & 0x3ffffff) << 2 & PHYS, x = who(to), f = x[2]?.kind == 'function' && sym[x[1]] != to ? `${x[1]}+${to - sym[x[1]]}` : x[1]; return (op == 2 ? 'j ' : 'jal ') + f; } if (!w) return 'nop';
  const key = a * 2 ** 32 + w; let t = names.get(key); if (t === undefined) { if (names.size > 50000) names.clear(); t = m.UTF8ToString(m._live_disassemble(0x80000000 + a, w)).replace(/\s+/g, ' ').trim(); names.set(key, t); } return t;
}
function showCode(pc, stretches, z, functions, tags) {
  let v = view; if (v.kind == 'now') v = who(pc)[2] || v; if (v.kind == 'hot') { const c = [stretches[0], z[0], functions[0]].filter(Boolean).sort((a, b) => b.cycles - a.cycles)[0]; v = !c ? v : c.g == 1 && c.pc !== undefined ? { kind: '68000', pc: c.pc } : c.g == 2 && c.pc !== undefined ? { kind: 'z80', pc: c.pc } : { kind: 'function', name: c.name }; } if (v.kind == 'hot68') v = stretches[0] ? { kind: '68000', pc: stretches[0].pc } : v;
  const inCache = new Set(tags), at = [1, 2, 3, 4].map(k => m._live_at(k) >>> 2); let from, end, rows = [], b;
  const lines = (a, to) => { const n = to - a >>> 2, W = n > 0 ? words(a, n) : [], H = u32(); for (let i = 0; i < n; i++) { const k = (a >>> 2) + i; rows.push([a + i * 4, n64(a + i * 4, W[i]), H[at[0] + k], H[at[1] + k], H[at[2] + k], H[at[3] + k], inCache.has((a + i * 4 & ~31) >>> 0) ? 1 : 0]); } };
  if (v.kind == '68000') {
    const same = map.blocks.filter(b => b.pc == v.pc && !b.gone), cyc = b => { const s = stretches.find(s => s.at == b.at); return s ? s.cycles : -1; }; b = same.sort((a, b) => cyc(b) - cyc(a))[0]; if (!b) return { ...v, rows, missing: true };
    from = b.at; end = Math.min(b.end, b.at + 6000); const n = Math.min(Math.max(b.n, 0), 300), M = n ? words(ptr(sym.marks) - (b.mark + n - 1) * 4, n).reverse() : [], starts = []; let p = b.pc & ~1, a = b.at;
    while (end - 4 > from && !peek(end - 4)) end -= 4; end = Math.min(end + 4, b.end); M.forEach((x, k) => { a += (k ? x & 255 : x & 0x7fff) * 4; starts.push([a, p, k + 1 < n ? M[k + 1] >>> 7 & 0xfe : 0]); p += (x >>> 16 & 15) * 2; });
    if (starts.length && starts[0][0] > from) { rows.push(['', 'on entry']); lines(from, starts[0][0]); }
    starts.forEach(([a, p, clocks], k) => { const [text, len] = dis68(p, word68), bytes = Array.from({ length: len }, (_, i) => byte68(p + i).toString(16).padStart(2, '0')).join('').replace(/(....)(?=.)/g, '$1 '); rows.push([hexa(p), text, clocks, bytes]); lines(a, k + 1 < starts.length ? starts[k + 1][0] : end); });
  } else if (v.kind == 'z80') {
    b = map.z.filter(b => b.lo == v.pc).pop(); if (!b) return { ...v, rows, missing: true }; from = b.at; end = Math.min(b.end, b.at + 6000); const source = []; for (let p = b.lo; p < b.hi;) { const [t, len] = disZ80(p, byteZ); source.push([hex4(p), t]); p += len; } while (end - 4 > from && !peek(end - 4)) end -= 4; end = Math.min(end + 4, b.end); lines(from, end); return { ...v, rows, source, from, end, pc80: b.lo, now: pc };
  } else if (v.kind == 'function') { const f = S.code.find(f => f[2] == v.name); if (!f) return { ...v, rows, missing: true }; from = f[0]; end = f[0] + Math.min(f[1], 40000); lines(from, end); return { ...v, rows, file: f[4], from, end, now: pc }; }
  return { ...v, rows, from, end, now: pc };
}

// ---- time ----
function autoPad(n) {     // as genprof does (main.c): through the menus with start and the buttons, then to the right, jumping and shooting
  const k = n & 127, r = n < 1500 ? k < 6 ? 0x80 : k > 63 && k < 70 ? n & 128 ? 0x40 : 0x10 : 0 : (n % 1000 < 800 ? 8 : 4) | (n % 50 < 12 ? 0x20 : 0) | (n % 24 < 6 ? 0x40 : 0) | (n % 170 < 8 ? 0x10 : 0) | (n % 600 < 5 ? 0x80 : 0);
  return ((r & 8 ? 1 << 24 : 0) | (r & 4 ? 1 << 25 : 0) | (r & 0x80 ? 1 << 28 : 0) | (r & 0x40 ? 1 << 30 : 0) | (r & 0x10 ? 1 << 31 : 0) | (r & 0x20 ? 1 << 18 : 0)) >>> 0;
}
let next = 0, partial = 0;
function tick() {
  looking = 0; if (!playing || !ready) return; const now = performance.now(); if (now < next - 1) return again(next - now); next = Math.max(next + 1000 / 60, now - 50);
  try {
    if (hunt) {       // as fast as it goes, one frame each in the counts, up to what is looked for
      const until = now + 30; do { clear(); m._live_pad(0, auto ? autoPad(frames) : held); while (!slice(0, 0)); if (endFrame()) { stop({ kind: 'dropped' }); return; } } while (performance.now() < until && hunt); if (now - lastPub > 1000) publish(); next = 0; return again(0);
    }
    if (slow == 1) { m._live_pad(0, auto ? autoPad(frames) : held); while (!slice(0, 0)); endFrame(); if (span && win.frames >= span) { publish(); clear(); } else if (!span && win.frames % 30 == 0) publish(); }
    else { m._live_pad(0, auto ? autoPad(frames) : held); if (slice(FIELD / slow, 0)) { endFrame(); publish(); clear(); partial = 0; } else if (++partial % 8 == 0) publish(); }
  } catch (e) { playing = false; postMessage({ error: 'The emulated N64 stopped: ' + (e.message || e) }); return; }
  again(Math.max(0, next - performance.now()));
}
const channel = typeof MessageChannel == 'function' ? new MessageChannel() : null; if (channel) channel.port1.onmessage = tick;
function again(ms) { if (looking) return; looking = 1; ms > 4 || !channel ? setTimeout(tick, ms - 2) : channel.port2.postMessage(0); }
function stop(why) { playing = false; hunt = ''; note = why; publish(); }
const DO = {
  async start(d) { await start(d); postMessage({ ready: true }); },
  load(d) { load(d.rom); playing = true; hunt = ''; next = 0; again(0); },
  play() { if (!ready) return; note = null; playing = true; hunt = ''; next = 0; clear(); again(0); publish(); }, pause() { stop(null); },
  frame() { if (!ready) return; clear(); m._live_pad(0, auto ? autoPad(frames) : held); while (!slice(0, 0)); endFrame(); stop({ kind: 'frame' }); },
  miss(d) { if (!ready) return; for (let k = 0; k < 200000; k++) { if (slice(0, 1)) { endFrame(); continue; } const kind = events ? events[3] & 7 : 9; if (d.code ? kind == 0 : kind == 1 || kind == 2) break; } if (!events) return stop(null); look(); const [now, was, pc, what] = events, w = d.code ? who : whoData; stop({ kind: d.code ? 'code' : 'data', place: what >>> 3 & 511, now: [now, ...w(now)], was: was == 0xffffffff ? null : [was, ...w(was)], by: who(pc), pc }); },
  drop() { if (!ready) return; note = null; hunt = 'dropped'; playing = true; next = 0; again(0); publish(); },
  slow(d) { slow = d.slow; partial = 0; next = 0; if (ready && slow > 1) clear(); }, span(d) { span = d.span; if (ready) clear(); }, auto(d) { auto = d.auto; }, pad(d) { held = d.pad >>> 0; }, view(d) { view = d.view; if (ready && !(playing && slow == 1 && !hunt)) publish(); }
};
onmessage = async e => { try { await DO[e.data.do](e.data); } catch (x) { playing = false; postMessage({ error: String(x.message || x) }); } };
