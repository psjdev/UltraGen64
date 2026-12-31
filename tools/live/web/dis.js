// 68000 and Z80 programs as text. word(a), byte(a): what lies there. Each gives [text, bytes].
const hex = (v, n = 0) => '$' + (v >>> 0).toString(16).padStart(n, '0');
const signed = (v, bits) => v << 32 - bits >> 32 - bits;
const disp = v => v < 0 ? '-' + hex(-v) : hex(v);

function dis68(pc, word) {
  const op = word(pc); let at = pc + 2;
  const next = () => { const w = word(at); at += 2; return w; }, long = () => { const h = next(); return (h << 16 | next()) >>> 0; };
  const x = op >> 9 & 7, m = op >> 3 & 7, r = op & 7, z = op >> 6 & 3, S = ['.b', '.w', '.l'];
  const CC = ['t', 'f', 'hi', 'ls', 'cc', 'cs', 'ne', 'eq', 'vc', 'vs', 'pl', 'mi', 'ge', 'lt', 'gt', 'le'], c = CC[op >> 8 & 15];
  const index = base => { const w = next(); return `${disp(signed(w, 8))}(${base},${w >> 15 ? 'a' : 'd'}${w >> 12 & 7}${w >> 11 & 1 ? '.l' : '.w'})`; };
  const ea = (m, r, size) => {
    switch (m) {
      case 0: return 'd' + r; case 1: return 'a' + r; case 2: return `(a${r})`; case 3: return `(a${r})+`; case 4: return `-(a${r})`;
      case 5: return `${disp(signed(next(), 16))}(a${r})`; case 6: return index('a' + r);
    }
    switch (r) {
      case 0: return hex(signed(next(), 16)) + '.w'; case 1: return hex(long()) + '.l';
      case 2: { const from = at; return `${hex(from + signed(next(), 16) & 0xffffff)}(pc)`; }
      case 3: { const from = at, w = next(); return `${hex(from + signed(w, 8) & 0xffffff)}(pc,${w >> 15 ? 'a' : 'd'}${w >> 12 & 7}${w >> 11 & 1 ? '.l' : '.w'})`; }
      case 4: return '#' + (size == 2 ? hex(long()) : hex(size ? next() : next() & 255));
    }
    return null;
  };
  const list = (w, down) => {
    const on = i => w >> (down ? 15 - i : i) & 1, out = [];
    for (const [base, n] of [[0, 'd'], [8, 'a']]) for (let i = 0; i < 8; i++) if (on(base + i)) { let e = i; while (e < 7 && on(base + e + 1)) e++; out.push(n + i + (e > i ? '-' + n + e : '')); i = e; }
    return out.join('/') || '#0';
  };
  const mem = m >= 2, alter = !(m == 7 && r > 1), dataAlter = m != 1 && alter, control = m == 2 || m >= 5 && !(m == 7 && r == 4), ok = !(m == 7 && r > 4);
  const text = () => {
    if (!ok && !(op >> 12 == 4 || op >> 12 == 6 || op >> 12 == 7 || op >> 12 == 14)) return null;
    switch (op >> 12) {
      case 0: {
        if (op & 0x100) {
          if (m == 1) { const d = disp(signed(next(), 16)), l = op & 0x40 ? '.l' : '.w'; return op & 0x80 ? `movep${l} d${x},${d}(a${r})` : `movep${l} ${d}(a${r}),d${x}`; }
          if (z ? !dataAlter : 0) return null; return `${['btst', 'bchg', 'bclr', 'bset'][z]} d${x},${ea(m, r, 0)}`;
        }
        if (x == 4) { if (m == 1 || z && !alter || m == 7 && r == 4) return null; const n = next() & 255; return `${['btst', 'bchg', 'bclr', 'bset'][z]} #${n},${ea(m, r, 0)}`; }
        const n = ['ori', 'andi', 'subi', 'addi', , 'eori', 'cmpi'][x]; if (!n || z == 3) return null;
        if ((op & 0x3f) == 0x3c && z < 2 && (x < 2 || x == 5)) return `${n}${S[z]} #${hex(z ? next() : next() & 255)},${z ? 'sr' : 'ccr'}`;
        if (!dataAlter) return null; const v = z == 2 ? long() : z ? next() : next() & 255; return `${n}${S[z]} #${hex(v)},${ea(m, r, z)}`;
      }
      case 1: case 2: case 3: {
        const s = [, 0, 2, 1][op >> 12], dm = op >> 6 & 7; if (m == 1 && !s || dm == 1 && !s || dm == 7 && x > 1) return null;
        const from = ea(m, r, s); return dm == 1 ? `movea${S[s]} ${from},a${x}` : `move${S[s]} ${from},${ea(dm, x, s)}`;
      }
      case 4: {
        const fixed = { 0x4e70: 'reset', 0x4e71: 'nop', 0x4e73: 'rte', 0x4e75: 'rts', 0x4e76: 'trapv', 0x4e77: 'rtr', 0x4afc: 'illegal' }[op]; if (fixed) return fixed;
        if (op == 0x4e72) return 'stop #' + hex(next()); if ((op & 0xfff0) == 0x4e40) return 'trap #' + (op & 15);
        if ((op & 0xfff8) == 0x4e50) return `link a${r},#${disp(signed(next(), 16))}`; if ((op & 0xfff8) == 0x4e58) return 'unlk a' + r;
        if ((op & 0xfff0) == 0x4e60) return op & 8 ? `move usp,a${r}` : `move a${r},usp`; if (!ok) return null;
        if ((op & 0xff80) == 0x4e80) return control ? (op & 0x40 ? 'jmp ' : 'jsr ') + ea(m, r) : null;
        if ((op & 0x1c0) == 0x1c0) return control ? `lea ${ea(m, r)},a${x}` : null; if ((op & 0x1c0) == 0x180) return m == 1 ? null : `chk ${ea(m, r, 1)},d${x}`; if (op & 0x100) return null;
        if (x < 4 && z == 3) { if (x == 1) return null; return x == 0 ? dataAlter ? `move sr,${ea(m, r, 1)}` : null : m == 1 ? null : `move ${ea(m, r, 1)},${x == 2 ? 'ccr' : 'sr'}`; }
        if (x < 4) return dataAlter ? ['negx', 'clr', 'neg', 'not'][x] + S[z] + ' ' + ea(m, r, z) : null;
        if (x == 4) {
          if (z == 0) return dataAlter ? 'nbcd ' + ea(m, r, 0) : null; if (z == 1) return m ? control ? 'pea ' + ea(m, r) : null : 'swap d' + r;
          if (m == 0) return 'ext' + S[z - 1] + ' d' + r; if (!(m == 4 || control && alter)) return null; const l = next(); return `movem${S[z - 1]} ${list(l, m == 4)},${ea(m, r)}`;
        }
        if (x == 5) return !dataAlter ? null : z == 3 ? 'tas ' + ea(m, r, 0) : `tst${S[z]} ${ea(m, r, z)}`;
        if (x == 6 && z > 1 && (m == 3 || control)) { const l = next(); return `movem${S[z - 1]} ${ea(m, r)},${list(l)}`; }
        return null;
      }
      case 5:
        if (z == 3) { if (m == 1) { const from = at; return `db${c == 'f' ? 'ra' : c} d${r},${hex(from + signed(next(), 16) & 0xffffff)}`; } return dataAlter ? `s${c} ${ea(m, r, 0)}` : null; }
        return !alter || m == 1 && !z ? null : `${op & 0x100 ? 'subq' : 'addq'}${S[z]} #${x || 8},${ea(m, r, z)}`;
      case 6: { const d = op & 255, to = d ? pc + 2 + signed(d, 8) : pc + 2 + signed(next(), 16); return `b${['ra', 'sr'][op >> 8 & 15] || c}${d ? '.s' : '.w'} ${hex(to & 0xffffff)}`; }
      case 7: return op & 0x100 ? null : `moveq #${disp(signed(op & 255, 8))},d${x}`;
      case 8: case 12: {
        const and = op >> 12 == 12; if (z == 3) return m == 1 ? null : `${and ? 'mul' : 'div'}${op & 0x100 ? 's' : 'u'}.w ${ea(m, r, 1)},d${x}`;
        if ((op & 0x1f0) == 0x100) return `${and ? 'abcd' : 'sbcd'} ${m ? `-(a${r}),-(a${x})` : `d${r},d${x}`}`;
        if (and && op & 0x100 && m < 2) return { 0x140: `exg d${x},d${r}`, 0x148: `exg a${x},a${r}`, 0x188: `exg d${x},a${r}` }[op & 0x1f8] || null;
        const n = (and ? 'and' : 'or') + S[z]; if (op & 0x100) return mem && alter ? `${n} d${x},${ea(m, r, z)}` : null; return m == 1 ? null : `${n} ${ea(m, r, z)},d${x}`;
      }
      case 9: case 13: {
        const n = op >> 12 == 9 ? 'sub' : 'add'; if (z == 3) { const s = op & 0x100 ? 2 : 1; return `${n}a${S[s]} ${ea(m, r, s)},a${x}`; }
        if (op & 0x100 && m < 2) return `${n}x${S[z]} ${m ? `-(a${r}),-(a${x})` : `d${r},d${x}`}`;
        if (op & 0x100) return alter ? `${n}${S[z]} d${x},${ea(m, r, z)}` : null; return m == 1 && !z ? null : `${n}${S[z]} ${ea(m, r, z)},d${x}`;
      }
      case 11:
        if (z == 3) { const s = op & 0x100 ? 2 : 1; return `cmpa${S[s]} ${ea(m, r, s)},a${x}`; }
        if (op & 0x100) return m == 1 ? `cmpm${S[z]} (a${r})+,(a${x})+` : alter ? `eor${S[z]} d${x},${ea(m, r, z)}` : null; return m == 1 && !z ? null : `cmp${S[z]} ${ea(m, r, z)},d${x}`;
      case 14: {
        const n = ['as', 'ls', 'rox', 'ro'], d = op & 0x100 ? 'l' : 'r'; if (z == 3) return op & 0x800 || !mem || !alter ? null : `${n[x & 3]}${d}.w ${ea(m, r, 1)}`;
        return `${n[m & 3]}${d}${S[z]} ${op & 0x20 ? 'd' + x : '#' + (x || 8)},d${r}`;
      }
    }
    return null;
  };
  const t = text(); return t ? [t, at - pc] : ['dc.w ' + hex(op, 4), 2];
}

function disZ80(pc, byte) {
  let at = pc, xy = '', d = null; const next = () => byte(at++ & 0xffff), wide = () => { const l = next(); return hex(l | next() << 8, 4); };
  let op = next(); while (op == 0xdd || op == 0xfd) { const n = byte(at & 0xffff); if (n == 0xdd || n == 0xfd || n == 0xed) return ['nop', at - pc]; xy = op == 0xdd ? 'ix' : 'iy'; op = next(); }
  const hl = xy || 'hl', ALU = ['add a,', 'adc a,', 'sub ', 'sbc a,', 'and ', 'xor ', 'or ', 'cp '], CC = ['nz', 'z', 'nc', 'c', 'po', 'pe', 'p', 'm'], y = op >> 3 & 7, z = op & 7, p = y >> 1, q = y & 1, RP = ['bc', 'de', hl, 'sp'];
  const at_hl = () => { if (!xy) return '(hl)'; if (d === null) d = signed(next(), 8); return `(${xy}${d < 0 ? '-' : '+'}${hex(Math.abs(d))})`; };
  const R = (i, plain) => i == 6 ? at_hl() : ['b', 'c', 'd', 'e', plain || !xy ? 'h' : xy + 'h', plain || !xy ? 'l' : xy + 'l', , 'a'][i];
  const jump = () => { const e = signed(next(), 8); return hex(at + e & 0xffff, 4); }, done = t => [t, at - pc];
  if (op == 0xcb) {
    if (xy) d = signed(next(), 8); const o = next(), b = o >> 3 & 7, r = xy ? 6 : o & 7, also = xy && (o & 7) != 6 && o >> 6 != 1 ? ',' + 'bcdehl?a'[o & 7] : '';
    return done(o < 64 ? `${['rlc', 'rrc', 'rl', 'rr', 'sla', 'sra', 'sll', 'srl'][b]} ${R(r)}${also}` : `${[, 'bit', 'res', 'set'][o >> 6]} ${b},${R(r)}${also}`);
  }
  if (op == 0xed) {
    const o = next(), y = o >> 3 & 7, z = o & 7, rr = ['bc', 'de', 'hl', 'sp'][y >> 1];
    if (o >> 6 == 2 && y > 3 && z < 4) return done([['ldi', 'cpi', 'ini', 'outi'], ['ldd', 'cpd', 'ind', 'outd'], ['ldir', 'cpir', 'inir', 'otir'], ['lddr', 'cpdr', 'indr', 'otdr']][y - 4][z]);
    if (o >> 6 != 1) return done('nop');
    switch (z) {
      case 0: return done(y == 6 ? 'in f,(c)' : `in ${R(y, 1)},(c)`); case 1: return done(y == 6 ? 'out (c),0' : `out (c),${R(y, 1)}`); case 2: return done(`${y & 1 ? 'adc' : 'sbc'} hl,${rr}`);
      case 3: { const a = wide(); return done(y & 1 ? `ld ${rr},(${a})` : `ld (${a}),${rr}`); } case 4: return done('neg'); case 5: return done(y == 1 ? 'reti' : 'retn'); case 6: return done('im ' + [0, 0, 1, 2][y & 3]);
    } return done(['ld i,a', 'ld r,a', 'ld a,i', 'ld a,r', 'rrd', 'rld', 'nop', 'nop'][y]);
  }
  switch (op >> 6) {
    case 1: if (op == 0x76) return done('halt'); { const mem = y == 6 || z == 6, a = R(y, mem); return done(`ld ${a},${R(z, mem)}`); }
    case 2: return done(ALU[y] + R(z));
    case 0: switch (z) {
      case 0: return done(y == 0 ? 'nop' : y == 1 ? "ex af,af'" : y == 2 ? 'djnz ' + jump() : y == 3 ? 'jr ' + jump() : `jr ${CC[y - 4]},${jump()}`);
      case 1: return done(q ? `add ${hl},${RP[p]}` : `ld ${RP[p]},${wide()}`);
      case 2: return done([() => 'ld (bc),a', () => 'ld a,(bc)', () => 'ld (de),a', () => 'ld a,(de)', () => `ld (${wide()}),${hl}`, () => `ld ${hl},(${wide()})`, () => `ld (${wide()}),a`, () => `ld a,(${wide()})`][y]());
      case 3: return done(`${q ? 'dec' : 'inc'} ${RP[p]}`); case 4: return done('inc ' + R(y)); case 5: return done('dec ' + R(y)); case 6: { const a = R(y); return done(`ld ${a},${hex(next(), 2)}`); }
    } return done(['rlca', 'rrca', 'rla', 'rra', 'daa', 'cpl', 'scf', 'ccf'][y]);
  }
  switch (z) {
    case 0: return done('ret ' + CC[y]); case 1: return done(q ? ['ret', 'exx', `jp (${hl})`, `ld sp,${hl}`][p] : 'pop ' + ['bc', 'de', hl, 'af'][p]);
    case 2: return done(`jp ${CC[y]},${wide()}`);
    case 3: return done([() => 'jp ' + wide(), , () => `out (${hex(next(), 2)}),a`, () => `in a,(${hex(next(), 2)})`, () => `ex (sp),${hl}`, () => 'ex de,hl', () => 'di', () => 'ei'][y]());
    case 4: return done(`call ${CC[y]},${wide()}`); case 5: return done(q ? 'call ' + wide() : 'push ' + ['bc', 'de', hl, 'af'][p]); case 6: return done(ALU[y] + hex(next(), 2));
  } return done('rst ' + hex(y * 8, 2));
}
if (typeof module == 'object') module.exports = { dis68, disZ80 };
