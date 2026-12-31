// test.cjs: what dis.js says, put through GNU's assemblers, gives the same bytes again
const fs = require('fs'), os = require('os'), path = require('path'), { execFileSync, spawnSync } = require('child_process'), { dis68, disZ80 } = require('./web/dis.js');
const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'dis')); let seed = 1, bad = 0; const rnd = () => (seed = Math.imul(seed, 1103515245) + 12345 >>> 0) >>> 16;
function check(name, items, as, objcopy, flags, lines = 1) {
  let left = items, wrong = [];
  for (let turn = 0; ; turn++) {
    fs.writeFileSync(dir + '/a.s', (lines == 1 ? 'o: ' : '') + left.map(i => i.source).join('\n') + '\n'); const r = spawnSync(as, [...flags, '-o', dir + '/a.o', dir + '/a.s'], { encoding: 'utf8', maxBuffer: 1 << 28 });
    const no = new Set([...r.stderr.matchAll(/a\.s:(\d+): Error/g)].map(m => Math.floor((m[1] - 1) / lines))); if (!no.size) { if (r.status) throw r.stderr; break; }
    wrong.push(...left.filter((_, i) => no.has(i)).map(i => i.text + '   (not accepted) ' + i.bytes.map(b => b.toString(16).padStart(2, 0)).join(' '))); left = left.filter((_, i) => !no.has(i)); if (turn > 5) throw 'errors stay: ' + r.stderr.slice(0, 500);
  }
  execFileSync(objcopy, ['-O', 'binary', '-j', '.text', dir + '/a.o', dir + '/a.bin']); const out = fs.readFileSync(dir + '/a.bin'); 
  for (const i of left) { const got = [...out.subarray(i.pc, i.pc + 16)]; if (i.bytes.slice(0, i.first).some((b, k) => b != got[k]) || i.again(got) != i.text) wrong.push(i.text + '   ' + [i.bytes, got.slice(0, i.bytes.length)].map(l => l.map(b => b.toString(16).padStart(2, 0)).join(' ')).join(' / ')); }
  console.log(`${name}: ${items.length} instructions, ${wrong.length} differ`); for (const w of wrong.slice(0, +process.env.N || 20)) console.log('  ' + w); bad += wrong.length;
}
const more = () => rnd() & 0xf800 | 16 + (rnd() & 127);       // (no values for which the assembler knows a shorter way)
const items68 = []; for (let op = 0; op < 65536; op += process.argv[2] == 'quick' ? 7 : 1) {
  const w = [op, more(), more(), more(), more()], pc = items68.length * 16, [text, len] = dis68(pc, a => w[a - pc >> 1] ?? 0); if (text.startsWith('dc.w') || (op & 0xf0ff) == 0x60ff) continue;
  items68.push({ text, pc, first: /^(or|and|sub|add|cmp)\.. #/.test(text) ? 0 : 2,         // (the assembler takes ori, andi and so on for these)
     again: b => dis68(pc, a => b[a - pc] << 8 | b[a - pc + 1])[0].replace(/^(or|and|sub|add|cmp)i(\.. .*,d\d$)/, op >> 12 ? '$1$2' : '$&'), bytes: w.slice(0, len / 2).flatMap(x => [x >> 8, x & 255]), source: `.org ${pc}; ` + text.replace(/\$(\w+)(?=\(pc)/, (_, h) => '.+' + (parseInt(h, 16) - pc << 8 >> 8)).replace(/^((?:b\w\w\.[sw]|db\w+ d\d,) ?)\$(\w+)/, (_, n, h) => n + '.+' + (parseInt(h, 16) - pc << 8 >> 8)).replace(/\$/g, '0x') });
}
check('68000', items68, 'm68k-linux-gnu-as', 'm68k-linux-gnu-objcopy', ['-m68000', '--register-prefix-optional', '--bitwise-or']);
const itemsZ = []; const one = first => { for (let k = 0; k < 4; k++) { const b = [...first, ...Array.from({ length: 5 }, () => rnd() & 1 ? 16 + (rnd() & 63) : 160 + (rnd() & 63))], pc = itemsZ.length * 16, [text, len] = disZ80(pc, a => b[a - pc] ?? 0); if (text == 'nop' && b[0]) return; itemsZ.push({ text, pc, first: /^(neg|im|ret|ld .*hl)/.test(text) ? 0 : b[0] != 0xdd && b[0] != 0xfd ? 2 : /^bit/.test(text) || !/i[xy]/.test(text) ? 0 : 4, again: g => disZ80(pc, a => g[a - pc] ?? 0)[0], bytes: b.slice(0, len), source: `.org ${pc}\n` + text.replace(/^((?:jr|djnz) (?:\w+,)?)\$(\w+)/, (_, n, h) => n + '.+' + (parseInt(h, 16) - pc)).replace(/\$/g, '0x') }); } };
for (let a = 0; a < 256; a++) { if (![0xcb, 0xdd, 0xed, 0xfd].includes(a)) one([a]); one([0xcb, a]); one([0xed, a]); if (![0xcb, 0xdd, 0xed, 0xfd].includes(a)) { one([0xdd, a]); one([0xfd, a]); } one([0xdd, 0xcb, rnd() & 255, a]); }
check('Z80', itemsZ, 'z80-unknown-coff-as', 'z80-unknown-coff-objcopy', ['-march=z80+sli+xyhl+xdcb+infc+outc0'], 2);
fs.rmSync(dir, { recursive: true }); process.exit(bad ? 1 : 0);
