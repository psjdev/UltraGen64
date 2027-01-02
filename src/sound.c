// Sound, the part that follows the program: register writes become changes to the FM state
// (fm.h) with their exact sample, and the PSG's waves are added up here.
#include <string.h>
#include "md.h"
#include "fm.h"
#include "z80.h"

// What the synthesis gets: commands, and two lists of what happens in which sample: a new value of the DAC, a change of the PSG's
// level (sample << 16 | value). Two sets, so that one can be worked on while the next frame fills the other. The RSP makes of the
// lists what it adds to each sample (expand in rsp_fm.S); the reference does it here (snd_expand()).
#define EDGES 3072          // three tones too fast to hear change the level in each sample, the noise and the writes a few hundred times
static u32 cmds[2][FM_CMDS] __attribute__((aligned(16))), edges0[EDGES] PLACE(second.b) __attribute__((aligned(16))), edges1[EDGES] PLACE(second.c) __attribute__((aligned(16))), words[2][SND_MAX + 4] __attribute__((aligned(16)));
static s16 stream[(SND_MAX + 64) * 2] __attribute__((aligned(16)));      // (on the N64 only the RSP uses it)
snd_lists_t snd_lists;
u32 *fm_cmd; s16 *fm_stream; int fm_ncmd;        // (set by snd_reset(): what starts out as something else than 0 lies where the stack is in the data cache)
#define MCLK_SAMPLE 1008
// What ports.S works with as well has a name of its own there.
#ifndef SHARED
#define SHARED(type, name, ...) extern type name __VA_ARGS__ asm("snd_" #name); type name __VA_ARGS__
#endif
SHARED(u8, reg, [2][256]);
SHARED(u16, latch);          // the register that the next byte of data is for, with its half << 8
SHARED(u8, keyon, [6]); static u8 fn_latch[2], fn3_latch;
static int cur;                 // samples already ordered this frame
SHARED(u32, frac);               // master clocks the frame's start lies behind sample 0
static s32 more; SHARED(s32, slope);     // clocks the sound of this frame is longer than the frame (see snd_stretch()), and that as 8192ths of the time (ports.S has this too)
SHARED(int, most);         // samples of this frame
static inline u32 place_of(u32 t) { return t + ((s32)t * slope >> 13) + frac; }        // where a time of the frame lies in its sound, from sample 0
SHARED(int, dac_at); SHARED(s16, dac_v); static u32 psg_sum;
static const u8 lfo_len[8] = { 108, 77, 71, 67, 62, 44, 8, 5 };
static struct { u32 quo; u8 cnt, en, freq, len; } lfo;       // (8 bytes: with more it lies far away from cur, where the stack is in the data cache)
static u64 ta_start, tb_start, base_t; SHARED(u8, t_run); SHARED(u8, t_flag); // timers; base_t is the frame's start

// The last two words are kept for the rest of the samples and the end, without which the RSP would go on into whatever lies
// behind. Once the others are used up, changes only happen in reg[] and keyon[], and the next frame starts with all of them
// (catch_up()).
u32 snd_full;                   // frames where that happened
static int full_on; static struct { int reset, rest; u8 keyon[6]; } full;      // rest: samples that no command orders yet; keyon: what the synthesis knows of
static inline void put(u32 c) { u32 *p = &fm_cmd[fm_ncmd++]; FRESH(p); *p = c; }
static __attribute__((noinline)) void is_full(u32 c) {
    if (!full_on) { full_on = 1; full.reset = full.rest = 0; memcpy(full.keyon, keyon, 6); snd_full++; }
    if (c & FMC_RUN) full.rest += c & 0xffff;
}
static inline void cmd(u32 c) { if (fm_ncmd < FM_CMDS - 2 && !full_on) put(c); else is_full(c); }
static inline void poke(u32 a, u32 v) { cmd(a << 16 | (v & 0xffff)); }
static inline void pokeb(u32 a, u32 v) { cmd(FMC_BYTE | a << 16 | (v & 0xff)); }

// register offsets +0 +4 +8 +C are S1 S3 S2 S4: the order the chip works in
static const u8 sh1[8][8] = {{7,7,7,7,7,7,7,7},{7,7,7,7,7,7,7,7},{7,7,7,7,7,7,1,1},{7,7,7,7,1,1,1,1},{7,7,7,1,1,1,1,0},{7,7,1,1,0,0,0,0},{7,7,1,1,0,0,0,0},{7,7,1,1,0,0,0,0}};
static const u8 sh2[8][8] = {{7,7,7,7,7,7,7,7},{7,7,7,7,2,2,2,2},{7,7,7,2,2,2,7,7},{7,7,2,2,7,7,2,2},{7,7,2,7,7,7,2,7},{7,7,7,2,7,7,2,1},{7,7,7,2,7,7,2,1},{7,7,7,2,7,7,2,1}};

#define BANK(ch) ((ch) > 2)
#define IN_BANK(ch) ((ch) > 2 ? (ch) - 3 : (ch))      // (the compiler makes ten instructions of a division by 3)
static void op_freq(int ch, int g, u32 *fnp, int *kcp) {        // the number and block an operator uses
    int b = BANK(ch), c = IN_BANK(ch); u32 lo, hi;
    if (ch == 2 && reg[0][0x27] & 0xc0 && g != 3) { static const u8 r3[3] = { 1, 0, 2 }; int k = r3[g]; lo = reg[0][0xa8 + k]; hi = reg[0][0xac + k]; }
    else { lo = reg[b][0xa0 + c]; hi = reg[b][0xa4 + c]; }
    u32 fn = (hi & 7) << 8 | lo; int bl = hi >> 3 & 7;
    static const u8 note[16] = { 0,0,0,0,0,0,0,1,2,3,3,3,3,3,3,3 };
    *fnp = fn | bl << 12; *kcp = bl << 2 | note[fn >> 7];
}
static u32 inc_was[4][6];
// Where the phase of an operator goes at each sample: from the note, with the vibrato, and the operator's own detune and multiple.
// For those from g up to end. (One function: in parts they threw each other out of the instruction cache at each step of the vibrato.)
static __attribute__((noinline)) void incs(int ch, int g, int end) {
    int kc; u32 fb; op_freq(ch, end == 4 ? 3 : g, &fb, &kc); u32 fn = fb & 0x7ff, bl = fb >> 12, fh = fn >> 4, pms = reg[BANK(ch)][0xb4 + IN_BANK(ch)] & 7; fn <<= 1;
    if (lfo.en && pms) {
        int p = lfo.cnt >> 2 & 31, l = p & 15; if (l & 8) l ^= 15;
        u32 fm = (fh >> sh1[pms][l]) + (fh >> sh2[pms][l]); if (pms > 5) fm <<= pms - 5; fm >>= 2;
        fn = (p & 16 ? fn - fm : fn + fm) & 0xfff;
    }
    u32 note = (fn << bl) >> 2;
    if (kc > 0x1c) kc = 0x1c; const u8 *v = &reg[BANK(ch)][0x30 + IN_BANK(ch)] + g * 4; u32 *was = &inc_was[g][ch], at = (FM_INC_HI + g * 16 + ch * 2) << 16;
    for (; g < end; g++, v += 4, was += 6, at += 16 << 16) {
        u32 m = *v & 15, dt = *v >> 4, f = note, d = 0;
        if (dt & 3) {
            static const u8 pd[8] = { 16, 17, 19, 20, 22, 24, 27, 29 };
            int sum = (kc >> 2) + 9 + ((dt & 3) == 3 | dt & 2); d = pd[(sum & 1) << 2 | (kc & 3)] >> (9 - (sum >> 1));
        }
        f = (dt & 4 ? f - d : f + d) & 0x1ffff;
        u32 inc = m ? f * m : f >> 1; inc &= 0xfffff;
        if (*was == inc) continue; *was = inc;      // the vibrato asks for all of them at each of its steps
        cmd(at | inc >> 6); cmd((at + ((FM_INC_LO - FM_INC_HI) << 16)) | (inc << 10 & 0xffff));
    }
}
#define OWN_NOTES(ch) ((ch) == 2 && reg[0][0x27] & 0xc0)        // channel 3 can have a note for each operator
static void set_inc(int ch, int g) { incs(ch, g, g + 1); }
static void set_incs(int ch) { if (OWN_NOTES(ch)) for (int g = 0; g < 4; g++) set_inc(ch, g); else incs(ch, 0, 4); }
// how much quieter the tremolo makes an operator that listens to it now (at rest the LFO holds it at its deepest: ECCO)
static inline u32 tremolo(int ch) {
    static const u8 as[4] = { 7, 3, 1, 0 }; u32 a = lfo.cnt & 0x40 ? lfo.cnt & 0x3f : lfo.cnt ^ 0x3f;
    return (a & 0x3f) << 1 >> as[reg[BANK(ch)][0xb4 + IN_BANK(ch)] >> 4 & 3];
}
static void set_tl(int ch, int g) {
    int b = BANK(ch), r = IN_BANK(ch) + g * 4; u32 v = (reg[b][0x40 + r] & 0x7f) << 3;
    // Mode 2 of channel 3 (CSM): the chip leaves out the total levels (Micro Machines), and each turn of timer A presses the keys.
    // That starts the waves over; programs that time samples with it do so every few samples, and nothing is heard (Vectorman 2).
    if (ch == 2 && (reg[0][0x27] & 0xc0) == 0x80) { if (reg[0][0x27] & 1) { poke(FM_TL + g * 16 + ch * 2, 0x3ff); return; } v = 0; }
    if (reg[b][0x60 + r] & 0x80) v += tremolo(ch);
    poke(FM_TL + g * 16 + ch * 2, v);
}
static struct { u8 at[24], n; struct { s16 level, heard; u8 mode, state, up, key, sl, lost, rate[4]; } o[32]; } ssg;
#define SSG_ON(o) (ssg.o[o].mode & 8)
static void set_rates(int ch, int g) {
    int b = BANK(ch), r = IN_BANK(ch) + g * 4, kc; u32 fb; op_freq(ch, g, &fb, &kc);
    int ks = kc >> (3 - (reg[b][0x50 + r] >> 6)), o = g << 3 | ch;
    int q[4] = { reg[b][0x50 + r] & 31, reg[b][0x60 + r] & 31, reg[b][0x70 + r] & 31, (reg[b][0x80 + r] & 15) << 1 | 1 };
    for (int s = 0; s < 4; s++) { int v = q[s] ? q[s] * 2 + ks : 0; if (v > 63) v = 63; ssg.o[o].rate[s] = v; pokeb(FM_RATE + (s << 5 | o), SSG_ON(o) ? 0 : v); }
    cmd(FMC_RELOAD | o);
}
static inline int sl_of(int v) { v >>= 4; return v == 15 ? 62 : v * 2; }
static void set_alg(int ch) {
    int b = BANK(ch), a = reg[b][0xb0 + IN_BANK(ch)] & 7, f = reg[b][0xb0 + IN_BANK(ch)] >> 3 & 7; u32 l = ch * 2;
    #define M(at, bits) poke(at + l, (bits) >> a & 1 ? 0xffff : 0)
    M(FM_M3_1, 0x22); M(FM_M3_2, 0x07); M(FM_M2_1, 0x79);
    M(FM_M4_1, 0x24); M(FM_M4_2, 0x08); M(FM_M4_3, 0x1f);
    M(FM_C1, 0x80); M(FM_C3, 0xe0); M(FM_C2, 0xf0);
    poke(FM_FB + l, f ? 64 << f : 0);
}
static void set_pan(int ch) {
    u32 v = reg[BANK(ch)][0xb4 + IN_BANK(ch)]; poke(FM_PANL + ch * 2, v & 0x80 ? 0xffff : 0); poke(FM_PANR + ch * 2, v & 0x40 ? 0xffff : 0);
}

// ---- SSG-EG: envelopes that start over, turn around or stay loud ----
// Few games use them, so the RSP knows nothing of them: it holds such an operator's level still, and the program follows the
// envelope here, sample by sample as the chip does, and orders each level that is heard. An operator whose tone has died away
// needs nothing until its next key-on (ssg_rests()): ssg.at has only the others.
u32 fm_ran;                     // samples made before this frame: the RSP's envelope clock (its third part, FM_EGCNT) goes by them
static inline int ssg_inc(int rate, u32 low) {        // what a tick of the envelope clock does at this rate: 0 nothing, else 1 to 4. low: the count, and here its lowest set bit
    if (rate < 48) { u32 t = (low & -low) >> (11 - (rate >> 2)); return !rate ? 0 : t == 1 ? 1 : t == 2 ? rate >> 1 & 1 : t == 4 ? rate & 1 : 0; }
    static const u8 more[4] = { 0, 1, 5, 7 }; int i = (rate >> 2) - 11 + (more[rate & 3] >> (low & 3) & 1); return i > 4 ? 4 : i;
}
// Ticks from count cnt on that surely do nothing at this rate: as many as this has bits set (the others only come up with the lowest bits clear)
static inline u32 ssg_idle(int rate) { return !rate ? 0xfff : rate < 48 ? (1 << (11 - (rate >> 2))) - 1 : 0; }
static inline int ssg_rests(int o) { return ssg.o[o].state == 3 && !ssg.o[o].key && ssg.o[o].level == 0x3ff && ssg.o[o].heard == 0x3ff; }
static __attribute__((noinline)) void ssg_run(int n) {
    int ran = fm_ran + cur, wait = 0, busy = 1; u32 idle = 0;
    int third = ran % 3, cnt = ran / 3 % 4095 + 1;     // where the envelope clock is: its count goes on after each third sample
    while (n) {
        if (!busy) {        // on to the next tick that may change something
            int k = 2 - third, t = -cnt & idle; if (t > 4095 - cnt) t = 4095 - cnt;
            k += t * 3; if (k >= n) { wait += n; break; } wait += k; n -= k; third = 2; cnt += t;
        }
        busy = 0; idle = 0xfff;
        for (int i = 0; i < ssg.n; i++) {
            int o = ssg.at[i], l = ssg.o[o].level, was = l, m = ssg.o[o].mode, st = ssg.o[o].state, next = st, key = ssg.o[o].key, up = ssg.o[o].up, again = 0, start = 0, at = (o >> 3) * 16 + (o & 7) * 2;
            if (l & 0x200) { start = !(m & 3); again = key && !(m & 1); if ((m & 3) == 2) up ^= 1; if ((m & 3) == 3) up = 1; }
            up &= key; int heard = (up ^ m >> 2) & key ? 512 - l & 0x3ff : l, stay = key && ((m & 7) == 5 || (m & 7) == 3);
            if (heard != ssg.o[o].heard) { if (wait) cmd(FMC_RUN | wait), wait = 0; poke(FM_LEVEL + at, heard); ssg.o[o].heard = full_on ? -1 : heard; }
            int rate = ssg.o[o].rate[again ? 0 : st], inc = third == 2 ? ssg_inc(rate, cnt) : 0;
            if (again) { next = 0; if (rate >= 62) l = 0; else if (!st && l && inc) l += (int)((u32)~l << inc) >> 5; }
            else if (!st) { if (!l) next = 1; else if (inc && rate < 62) l += (int)((u32)~l << inc) >> 5; }
            else {
                if (st == 1 && l >> 4 == ssg.o[o].sl) next = 2; else if (l < 512 && inc) l += 4 << (inc - 1);
                if (was & 0x200 && !stay) next = 3, l = 0x3ff;
            }
            if (start) { if (wait) cmd(FMC_RUN | wait), wait = 0; poke(FM_PH_HI + at, 0); poke(FM_PH_LO + at, 0); }
            if (l != was || next != st || up != ssg.o[o].up || start) busy = 1;
            ssg.o[o].level = l; ssg.o[o].state = next; ssg.o[o].up = up;
            if (st == 0 || l < 512) idle &= ssg_idle(rate);
            if (ssg_rests(o)) { ssg.n--; for (int k = i--; k < ssg.n; k++) ssg.at[k] = ssg.at[k + 1]; }
        }
        wait++; n--; if (++third == 3) { third = 0; if (++cnt > 4095) cnt = 1; }
        if (!ssg.n) { wait += n; break; }
    }
    if (wait) cmd(FMC_RUN | wait);
}
static inline void run(int n) { if (ssg.n) ssg_run(n); else cmd(FMC_RUN | n); }
static void ssg_list(void) { ssg.n = 0; for (int o = 0; o < 32; o++) if (SSG_ON(o) && !ssg_rests(o)) ssg.at[ssg.n++] = o; }
static inline void dac_run_to(int s);
static void key(int ch, int bits) {     // bit per group
    int b = BANK(ch); if (fm_ncmd > FM_CMDS - 128) is_full(0);     // (all of it or nothing, with a step of the LFO on the way: see catch_up())
    for (int i = 1; i <= 4; i++) {
        int g = i & 3; if (!g && cur < most && (bits ^ keyon[ch]) & 1) dac_run_to(cur + 1);     // S1 hears of it a sample later
        int on = bits >> g & 1, was = keyon[ch] >> g & 1, o = g << 3 | ch; if (on == was) continue;
        if (SSG_ON(o)) {
            if (on) { poke(FM_PH_HI + g * 16 + ch * 2, 0); poke(FM_PH_LO + g * 16 + ch * 2, 0); ssg.o[o].state = 0; ssg.o[o].up = 0; if (ssg.o[o].rate[0] >= 62) ssg.o[o].level = 0; }
            else ssg.o[o].level = ssg.o[o].heard & 0x3ff, ssg.o[o].state = 3;
            ssg.o[o].key = on; ssg_list(); continue;
        }
        if (on) {
            int kc; u32 fb; op_freq(ch, g, &fb, &kc); int r = IN_BANK(ch) + g * 4, ar = reg[b][0x50 + r] & 31;
            int v = ar ? ar * 2 + (kc >> (3 - (reg[b][0x50 + r] >> 6))) : 0;
            poke(FM_PH_HI + g * 16 + ch * 2, 0); poke(FM_PH_LO + g * 16 + ch * 2, 0);
            if (v >= 62) { poke(FM_LEVEL + g * 16 + ch * 2, 0); pokeb(FM_STATE + o, reg[b][0x80 + r] >> 4 ? 1 : 2); } else pokeb(FM_STATE + o, 0);
        } else pokeb(FM_STATE + o, 3);
        cmd(FMC_RELOAD | o);
    }
    keyon[ch] = bits;
}

// The LFO takes a step when all bits of its rate's number are set in a counter of samples. The counter goes on whatever is
// written: after a change of rate it can lie beyond the new number, and then the next count that has those bits ends it.
static int lfo_left(void) {
    int len = lfo.len, q = lfo.quo, n = 0; if (q <= len) return len - q;
    while ((q & len) != len) q = (q + 1) & 127, n++;
    return n;
}
// order samples up to this one; the vibrato and tremolo steps on the way are changes too
// Which channels listen to it: a bit each for the vibrato; eight further up for a tremolo that moves at each step; another eight
// for the weakest one, which moves at every fourth step, as the vibrato does.
static u32 lfo_hear;
static u32 lfo_turns;           // the steps (of 32, by lfo.cnt >> 2) at which the vibrato of one of them changes: at most of the others it stays as it is
static const u32 vib_turns[8] = { 0, 0x10101010, 0x24482448, 0x54545454, 0x66cc66cc, 0x76dc76dc, 0x76dc76dc, 0x76dc76dc };      // (from sh1 and sh2)
static void lfo_listens(int ch, u32 v) {
    u32 ams = v >> 4 & 3; lfo_hear = (lfo_hear & ~(0x10101 << ch)) | (v & 7 ? 1 << ch : 0) | (ams > 1 ? 0x100 << ch : ams << (ch + 16));
    lfo_turns = 0; for (int c = 0; c < 6; c++) if (lfo_hear >> c & 1) lfo_turns |= vib_turns[(c == ch ? v : reg[BANK(c)][0xb4 + IN_BANK(c)]) & 7];
}
static __attribute__((noinline)) void lfo_run_to(int s) {
    if (!lfo_hear) {        // nobody: one piece, and only the count
        int n = s - cur, left = lfo_left(); if (n <= 0) return;
        run(n); cur = s; if (n < left) { lfo.quo += n; return; }
        n -= left; lfo.cnt = (lfo.cnt + 1 + n / lfo.len) & 127; lfo.quo = n % lfo.len; return;
    }
    while (cur < s) {
        int n = 0, most = s - cur, left = lfo_left(), cnt = lfo.cnt; u32 h = 0;
        for (; !h; left = lfo.len) {        // up to the next step that somebody hears
            if (left > most - n) { lfo.quo += most - n; n = most; break; }
            n += left; lfo.quo = 0; cnt = (cnt + 1) & 127;
            h = lfo_hear & (cnt & 3 ? 0x3f00 : lfo_turns >> (cnt >> 2) & 1 ? 0x3f3f3f : 0x3f3f00);
        }
        lfo.cnt = cnt; if (n) { run(n); cur += n; }
        for (int ch = 0; h; ch++, h = h >> 1 & 0x1f1f1f) {
            if (!(h & 0x10101)) continue;
            int b = BANK(ch); const u8 *r = &reg[b][0x60 + IN_BANK(ch)];
            if (h & 1 && vib_turns[r[0x54] & 7] >> (cnt >> 2) & 1) set_incs(ch);
            if (!(h & 0x10100)) continue;
            if (OWN_NOTES(ch)) { for (int g = 0; g < 4; g++) if (r[g * 4] & 0x80) set_tl(ch, g); continue; }
            u32 quiet = tremolo(ch), at = (FM_TL + ch * 2) << 16;
            for (const u8 *e = r + 16; r < e; r += 4, at += 16 << 16) if (*r & 0x80) cmd(at | (((r[-0x20] & 0x7f) << 3) + quiet));
        }
    }
}
// (asked at each write that changes something, most of them in the sample that is reached already: nothing is saved on the stack for that)
static __attribute__((noinline)) void dac_run_on(int s) {
    if (s > SND_MAX) s = SND_MAX;
    if (lfo.en) { lfo_run_to(s); return; }
    int n = s - cur, k = n, left = lfo_left(); if (n <= 0) return;
    if (n >= left) k = (n - left) % lfo.len, lfo.quo = 0;
    lfo.quo += k; if (ssg.n) ssg_run(n), cur = s; else cur = s, cmd(FMC_RUN | n);
}
static inline void dac_run_to(int s) { if (s > cur) dac_run_on(s); }
static __attribute__((noinline)) void ssg_set(int ch, int g, int v) {
    int o = g << 3 | ch, was = SSG_ON(o), on = v & 8; ssg.o[o].mode = v & 15; if (on == was) return;
    int key = keyon[ch] >> g & 1;
    if (on) ssg.o[o].key = key, ssg.o[o].level = 0x3ff, ssg.o[o].heard = -1, ssg.o[o].up = 0, ssg.o[o].state = 3, ssg.o[o].sl = sl_of(reg[BANK(ch)][0x80 + IN_BANK(ch) + g * 4]);     // (in the middle of a tone: from its end on)
    else poke(FM_LEVEL + g * 16 + ch * 2, ssg.o[o].level), pokeb(FM_STATE + o, key ? ssg.o[o].state : 3);
    if (full_on) ssg.o[o].lost = !on;
    ssg_list(); set_rates(ch, g);
}
static inline int sample_at(u32 t) { int s = place_of(t) / MCLK_SAMPLE; return s < most ? s : most; }

static u32 ta_len(void) { return (1024 - (reg[0][0x24] << 2 | (reg[0][0x25] & 3))) * MCLK_SAMPLE; }
static u32 tb_len(void) { return (256 - reg[0][0x26]) * 16 * MCLK_SAMPLE; }
SHARED(u32, t_next);         // nothing happens to the timers before this time of the frame
#ifdef N64           // (not among the small variables: that would move the busiest ones to other lines of the data cache)
#define APART PLACE(first.sound)      // (just in front of md, which the Z80 needs at the same time: a line of its own)
#else
#define APART
#endif
SHARED(APART s32, busy); SHARED(APART u32, told);  // when the last byte came, the chip needs MCLK_BUSY for it; its last answer, and << 8 for how many pictures it stays on the pins
#define LINGERS 14
static __attribute__((noinline)) void timers_step(u64 t) {
    if (t_run & 1 && t >= ta_start + ta_len()) { u32 l = ta_len(); ta_start += (t - ta_start) / l * l; if (reg[0][0x27] & 4) t_flag |= 1; }
    if (t_run & 2 && t >= tb_start + tb_len()) { u32 l = tb_len(); tb_start += (t - tb_start) / l * l; if (reg[0][0x27] & 8) t_flag |= 2; }
    u64 n = base_t + 0x7fffffff; if (t_run & 1 && ta_start + ta_len() < n) n = ta_start + ta_len(); if (t_run & 2 && tb_start + tb_len() < n) n = tb_start + tb_len();
    t_next = n > base_t ? n - base_t : 0;
}
static inline void timers(u32 t) { if (t >= t_next) timers_step(base_t + t); }
#define MCLK_BUSY (32 * 6 * 7)     // after a byte of data the chip needs 32 of its steps
#define BUSY(t) ((s32)(t) - busy < MCLK_BUSY)
static inline u32 answer(u32 t) { u32 v = t_flag | BUSY(t) << 7; told = v | LINGERS << 8; return v; }
__attribute__((noinline, section(".text.asks"))) u32 fm_status_late(u32 t) { timers_step(base_t + t); return answer(t); }
#ifndef N64          // there in ports.S
u32 fm_status(u32 t) { return __builtin_expect(t >= t_next, 0) ? fm_status_late(t) : answer(t); }       // (some programs ask a thousand times a picture)
#endif
u32 fm_status_68k(u32 t) { u32 v = fm_status(t); told += 256; return v; }     // (the Z80 may have heard something else before: fm_wait() has to know)
u32 fm_echo(void) { return told >> 8 ? told & 255 : 0; }      // the other three addresses: the last answer stays on the pins for a while

// master clocks from t until the status can change by itself
u32 fm_wait(u32 t) {
    u8 f = t_flag; timers(t); if (t_flag != f || (!BUSY(t) && (told & 0x80 || (told >> 8 > LINGERS && (s32)t - busy < 4000 + MCLK_BUSY)))) return 0;     // it changed after the last look, or may have
    u64 at = base_t + t, n = at + (BUSY(t) ? busy + MCLK_BUSY - t : 1000000);
    if (t_run & 1 && ta_start + ta_len() < n) n = ta_start + ta_len(); if (t_run & 2 && tb_start + tb_len() < n) n = tb_start + tb_len();
    return n - at;
}

// The same for the Z80 (z_back in z80_entry.S), in its clocks: how long the status stays v, 0 if it's something else by now
u32 fm_stays(u32 t, u32 v) {
    timers(t); if ((t_flag | BUSY(t) << 7) != v) return 0;
    u64 at = base_t + t, n = at + (BUSY(t) ? busy + MCLK_BUSY - t : 1000000);
    if (t_run & 1 && ta_start + ta_len() < n) n = ta_start + ta_len(); if (t_run & 2 && tb_start + tb_len() < n) n = tb_start + tb_len();
    return (u32)(n - at) / 15;
}

static inline int key_ch(u32 v) { return (v & 3) + (v & 4 ? 3 : 0); }
static inline int key_bits(u32 v) { return (v >> 4 & 9) | (v >> 5 & 2) | (v >> 3 & 4); }        // (operators 1, 3, 2, 4 from bit 4 on: here 1, 2, 3, 4)
__attribute__((noinline)) void wr_more(u32 t, u32 at, u32 v) {
    int b = at >> 8, r = at & 255; u8 old = reg[b][r]; int g = r >> 2 & 3, c = r & 3, ch = b * 3 + c;
    if (b == 0 && r < 0x30) {
        switch (r) {
        case 0x24: case 0x25: case 0x26: timers(t); reg[0][r] = v; t_next = 0; return;
        case 0x27:
            timers(t); reg[0][r] = v;
            if (v & 1) { if (!(t_run & 1)) ta_start = base_t + t; } if (v & 2) { if (!(t_run & 2)) tb_start = base_t + t; }
            t_run = v & 3; t_next = 0; if (v & 0x10) t_flag &= ~1; if (v & 0x20) t_flag &= ~2;
            if ((old ^ v) & 0xc0 || ((old ^ v) & 1 && v & 0x80)) { dac_run_to(sample_at(t)); for (g = 0; g < 4; g++) { set_inc(2, g); set_rates(2, g); set_tl(2, g); } }
            return;
        case 0x22: if (old == v) return; dac_run_to(sample_at(t)); reg[0][r] = v; lfo.freq = v & 7; lfo.len = lfo_len[v & 7];
            { int en = v >> 3 & 1; if (lfo.en != en) { lfo.en = en; lfo.cnt = 0; for (ch = 0; ch < 6; ch++) { set_incs(ch); for (g = 0; g < 4; g++) set_tl(ch, g); } } }
            return;
        case 0x28: dac_run_to(sample_at(t)); key(key_ch(v), key_bits(v)); return;
        case 0x2b: if (old == v) return; dac_run_to(sample_at(t)); reg[0][r] = v; poke(FM_DACEN + 10, v & 0x80 ? 0xffff : 0); return;
        }
        reg[0][r] = v; return;
    }
    if (c == 3 || at == 0x128) return;
    if (r >= 0xa0 && r < 0xb0) {
        if (r >= 0xac) { fn3_latch = v; return; }
        if (r >= 0xa8) { if (b) return; dac_run_to(sample_at(t)); reg[0][r] = v; reg[0][r + 4] = fn3_latch; if (reg[0][0x27] & 0xc0) for (g = 0; g < 3; g++) { set_inc(2, g); set_rates(2, g); } return; }
        if (r >= 0xa4) { fn_latch[0] = v; return; }
        dac_run_to(sample_at(t)); int hc = reg[b][r + 4] != fn_latch[0] || (old ^ v) & 0x80; reg[b][r] = v; reg[b][r + 4] = fn_latch[0];
        set_incs(ch); if (hc) for (g = 0; g < 4; g++) set_rates(ch, g);
        return;
    }
    if (old == v) return;
    dac_run_to(sample_at(t)); reg[b][r] = v;
    switch (r >> 4) {
    case 3: set_inc(ch, g); break;
    case 4: set_tl(ch, g); break;
    case 5: case 7: set_rates(ch, g); break;
    case 6: if ((old ^ v) & 0x80) set_tl(ch, g); if ((old ^ v) & 0x7f) set_rates(ch, g); break;
    case 8: { pokeb(FM_SL + (g << 3 | ch), ssg.o[g << 3 | ch].sl = sl_of(v)); set_rates(ch, g); break; }
    case 9: ssg_set(ch, g, v); break;
    case 11: if (r < 0xb4) set_alg(ch); else { set_pan(ch); if ((old ^ v) & 0x37) lfo_listens(ch, v); if ((old ^ v) & 0x37) { set_incs(ch); for (g = 0; g < 4; g++) set_tl(ch, g); } } break;
    }
}
static inline void dac_put(int s, s16 v) {
    if (s < dac_at) s = dac_at; dac_at = s; if (v == dac_v) return;
    dac_v = v; if (s >= most) return;
    u32 *p = &snd_lists.word[snd_lists.nword]; if (snd_lists.nword && p[-1] >> 16 == s) p--; else { snd_lists.nword++; FRESH(p); }
    *p = s << 16 | (u16)v;
}
#ifndef N64          // there in ports.S
static inline void wr(u32 t, u32 at, u32 v) {
    int b = at >> 8, r = at & 255;
    if (b == 0 && r == 0x2a) {      // a sample for channel 6: the common write, no order needed
        dac_put(sample_at(t), (s16)((v ^ 0x80) << 8)); return;
    }
    if (b == 0 && r == 0x27 && v == reg[0][0x27] && (v & 3) == t_run) { timers(t); if (v & 0x10) t_flag &= ~1; if (v & 0x20) t_flag &= ~2; return; }      // only the flags
    // what changes nothing, from drivers that write everything over and over (Burning Force lets a key go 463 times a picture)
    if (r == 0x28 ? b || (v & 3) == 3 || keyon[key_ch(v)] == key_bits(v) : r >= 0x30 && r - 0xa0 >= 16u && reg[b][r] == v) return;
    wr_more(t, at, v);
}
void fm_write(u32 t, int port, u32 v) { if (port & 1) busy = t, wr(t, latch, v); else latch = (port & 2) << 7 | v; }
#endif
static void op_off(int ch, int g) { pokeb(FM_STATE + (g << 3 | ch), 3); poke(FM_LEVEL + g * 16 + ch * 2, 0x3ff); }
static void fm_init_state(void) {
    if (fm_ncmd > FM_CMDS - 400) is_full(0); if (full_on) full.reset = 1, memset(full.keyon, 0, 6);
    memset(inc_was, 255, sizeof inc_was);
    memset(reg, 0, sizeof reg); memset(keyon, 0, sizeof keyon); memset(&lfo, 0, sizeof lfo); lfo.len = lfo_len[0]; memset(&ssg, 0, sizeof ssg); t_run = t_flag = 0; t_next = 0; fn_latch[0] = fn3_latch = 0; dac_v = 0; latch = 0;
    poke(FM_DACEN + 10, 0); lfo_hear = 0;
    for (int ch = 0; ch < 6; ch++) {
        reg[BANK(ch)][0xb4 + IN_BANK(ch)] = 0xc0; set_alg(ch); set_pan(ch);
        for (int g = 0; g < 4; g++) {
            pokeb(FM_SL + (g << 3 | ch), 0); op_off(ch, g);
            set_inc(ch, g); set_tl(ch, g); set_rates(ch, g);
        }
    }
}
static __attribute__((noinline)) void catch_up(void) {      // after a frame with too many changes
    u8 want[6]; memcpy(want, keyon, 6); memcpy(keyon, full.keyon, 6); full_on = 0; memset(inc_was, 255, sizeof inc_was);
    poke(FM_DACEN + 10, reg[0][0x2b] & 0x80 ? 0xffff : 0);
    for (int ch = 0; ch < 6; ch++) {
        set_alg(ch); set_pan(ch);
        for (int g = 0; g < 4; g++) {
            ssg.o[g << 3 | ch].heard = -1; pokeb(FM_SL + (g << 3 | ch), sl_of(reg[BANK(ch)][0x80 + IN_BANK(ch) + g * 4]));
            if (full.reset) op_off(ch, g);
            int o = g << 3 | ch, key = want[ch] >> g & 1; if (ssg.o[o].lost) ssg.o[o].lost = 0, poke(FM_LEVEL + g * 16 + ch * 2, ssg.o[o].level), pokeb(FM_STATE + o, !key ? 3 : ssg.o[o].state == 3 ? 0 : ssg.o[o].state);
            set_inc(ch, g); set_tl(ch, g); set_rates(ch, g);
        }
    }
    ssg_list(); for (int ch = 0; ch < 6; ch++) key(ch, want[ch]);
}
__attribute__((noinline, section(".text.asks"))) void fm_reset(u32 t) { dac_run_to(sample_at(t)); dac_put(dac_at, 0); fm_init_state(); }        // the reset line

// ---- PSG ----
static struct { u16 period[4]; u8 vol[4], latch, noise; s32 left[4]; u8 out[4], half; u32 lfsr; } psg;     // out: 2 = changing too fast to hear, half the level comes through
static s32 psg_t, psg_amp[4], psg_part;     // times in master clocks from sample 0; psg_t may be a little before it
// The chip's own steps as Nuked-PSG has them: about two decibels at first, more and more below that. Against the FM as loud as in
// Nuked-MD and Genesis Plus GX (0.35 of one full FM voice)
static const s16 vol[16] = { 2629, 2029, 1634, 1274, 1004, 763, 601, 457, 347, 253, 189, 134, 90, 50, 24, 0 };
static s32 psg_over[4], psg_rest;       // what comes in the next frame's first samples; what the list had no room for
#define PART 128                // the RSP works on so many samples at a time, and wants the changes in that order
static inline void change(u32 i, s32 d) {
    if (!d) return;
    if (i >= (u32)most) { if (i < (u32)most + 4) psg_over[i - most] += d; return; }
    if (snd_lists.nedge >= EDGES - 4) { psg_rest += d; return; }
    u32 *p = &snd_lists.edge[snd_lists.nedge++]; FRESH(p); *p = i << 16 | (d & 0xffff); psg_sum += d;
}
static inline void step(s32 t, s32 d) {         // the level changes by d at t: in one sample and the next, by where in it that is
    if (t < 0) t = 0; u32 i = t / MCLK_SAMPLE, f = t % MCLK_SAMPLE;
    s32 b = d * (s32)f / MCLK_SAMPLE; change(i, d - b); change(i + 1, b);
}
#define TICK 240                                // the PSG counts at the Z80 clock / 16
static void psg_level(int c, s32 t) { s32 a = psg.out[c] ? vol[psg.vol[c]] >> (psg.out[c] - 1) : 0; if (a != psg_amp[c]) { step(t, a - psg_amp[c]); psg_amp[c] = a; } }
static __attribute__((noinline)) void psg_run_part(s32 t) {
    if (t <= psg_t) return;
    s32 n = (t - psg_t) / TICK; if (!n) return;
    for (int c = 0; c < 3; c++) if (psg.period[c] <= 1) { psg.out[c] = 2; psg_level(c, psg_t); }        // (first, because that is before everything else)
    for (int c = 0; c < 4; c++) {
        s32 p = c < 3 ? psg.period[c] : (psg.noise & 3) == 3 ? psg.period[2] : 16 << (psg.noise & 3);
        if (c < 3 && p <= 1) continue;
        if (psg.out[c] == 2) psg.out[c] = 1;
        if (!p) p = 1;
        s32 l = psg.left[c];
        if (psg.vol[c] == 15 && !psg_amp[c]) {  // silent: only keep count
            if (l > n) psg.left[c] = l - n;
            else { s32 k = (n - l) / p + 1; psg.left[c] = l + k * p - n; if (c < 3) psg.out[c] ^= k & 1; }
            continue;
        }
        if (c < 3 && l <= n) {                  // a tone: every edge by itself, the place of the next one by adding
            s32 at = psg_t + l * TICK, a = vol[psg.vol[c]], o = psg.out[c], amp = psg_amp[c], k = (n - l) / p + 1;
            u32 i = 0, f = 0, di = p * TICK / MCLK_SAMPLE, df = p * TICK % MCLK_SAMPLE;
            l += k * p; psg.left[c] = l - n;
            for (; k && at < 0; k--, at += p * TICK) { o ^= 1; s32 d = (o ? a : 0) - amp; amp += d; change(0, d); }
            if (k) i = at / MCLK_SAMPLE, f = at % MCLK_SAMPLE;
            u32 was = i; s32 now = 0, next = 0;         // (several edges in one sample are one change)
            for (; k; k--) {
                o ^= 1; s32 d = (o ? a : 0) - amp; amp += d;
                if (i != was) { change(was, now); if (i == was + 1) now = next; else change(was + 1, next), now = 0; next = 0; was = i; }
                s32 b = d * (s32)f / MCLK_SAMPLE; now += d - b; next += b;
                i += di; f += df; if (f >= MCLK_SAMPLE) f -= MCLK_SAMPLE, i++;
            }
            change(was, now); change(was + 1, next);
            psg.out[c] = o; psg_amp[c] = amp; continue;
        }
        // the noise: every second edge shifts it, and only a change of its bit is heard
        if (l <= n) {
            s32 at = psg_t + l * TICK, a = vol[psg.vol[3]], amp = psg_amp[3], k = (n - l) / p + 1; u32 s = psg.lfsr, white = psg.noise & 4;
            l += k * p; int half = psg.half, o = psg.out[3]; psg.half = (half + k) & 1; if (half) at += p * TICK;
            for (k = (k + !half) >> 1; k; k--, at += 2 * p * TICK) {
                o = s & 1; s32 d = (o ? a : 0) - amp; s = s >> 1 | ((white ? s ^ s >> 3 : s) & 1) << 15;
                if (d) { step(at, d); amp += d; }
            }
            psg.lfsr = s; psg.out[3] = o; psg_amp[3] = amp;
        }
        psg.left[c] = l - n;
    }
    psg_t += n * TICK;
}
static inline void psg_run(s32 t) { for (; t > psg_part; psg_part += PART * MCLK_SAMPLE) psg_run_part(psg_part); psg_run_part(t); }
void psg_write(u32 t, u32 v) {
    // The 68000 may have waited for the Z80's bus until long after the end; snd_frame_next() carries over three samples.
    t = place_of(t); u32 last = (most + 2) * MCLK_SAMPLE - 1; if (t > last) t = last; psg_run(t);
    int r = v & 0x80 ? (psg.latch = v >> 4 & 7) : psg.latch, c = r >> 1;
    if (r & 1) { psg.vol[c] = v & 15; psg_level(c, psg_t > (s32)t ? psg_t : (s32)t); }
    else if (c == 3) { psg.noise = v & 7; psg.lfsr = 0x8000; }
    else if (v & 0x80) psg.period[c] = (psg.period[c] & 0x3f0) | (v & 15); else psg.period[c] = (psg.period[c] & 15) | (v & 0x3f) << 4;
}
// What the RSP does with the lists, for the reference: into fm_stream for each sample the DAC's value and the PSG's
void snd_expand(int n) {
    static s32 d[SND_MAX + 2]; memset(d, 0, sizeof d); const u32 *w = snd_lists.word; s32 s = (s16)snd_lists.start; s16 v = snd_lists.start >> 16;
    for (const u32 *e = snd_lists.edge; *e != SND_END; e++) d[*e >> 16] += (s16)*e;
    for (int i = 0; i < n; i++) { if (*w >> 16 == i) v = *w++; s += d[i]; fm_stream[i * 2] = v; fm_stream[i * 2 + 1] = s; }
}
static void lists_begin(int k) {
    snd_lists.edge = k ? edges1 : edges0; snd_lists.word = words[k]; snd_lists.nedge = snd_lists.nword = 0; snd_lists.start = (u32)(u16)dac_v << 16 | (psg_sum & 0xffff);
    dac_at = 0; psg_part = PART * MCLK_SAMPLE + TICK;       // (a tick more: then all that is still to come is past the part's end)
}
void snd_reset(void) {
    if (!fm_cmd) fm_cmd = cmds[0], fm_stream = stream;
    memset(&psg, 0, sizeof psg); for (int i = 0; i < 4; i++) { psg.vol[i] = 15; psg.left[i] = 1; } psg.lfsr = 0x8000;
    memset(psg_amp, 0, sizeof psg_amp); memset(psg_over, 0, sizeof psg_over); psg_t = 0; psg_sum = psg_rest = 0;
    cur = dac_at = fm_ncmd = 0; frac = more = slope = 0; base_t = 0; busy = -MCLK_BUSY; told = 0; full_on = 0; most = LINES ? LINES * MCLK_LINE / MCLK_SAMPLE : SND_MAX - 1; fm_init_state();
    lists_begin(fm_cmd != cmds[0]);
}
static __attribute__((noinline, section(".text.asks"))) void frame_over(u32 t) { timers(t); base_t += t; t_next = 0; busy = busy - (s32)t > -8000 ? busy - (s32)t : -8000; if (told >> 8) told -= 256; }
int snd_frame_end(void) {
    u32 t = LINES * MCLK_LINE; int n = most;
    frame_over(t);
    dac_run_to(n); fm_ran += n; if (full_on && full.rest) put(FMC_RUN | full.rest); put(FMC_END); psg_run(n * MCLK_SAMPLE);
    if (psg_rest) snd_lists.edge[snd_lists.nedge++] = (n - 1) << 16 | (psg_rest & 0xffff), psg_sum += psg_rest, psg_rest = 0;
    snd_lists.edge[snd_lists.nedge++] = snd_lists.word[snd_lists.nword++] = SND_END; dac_at = n;
    return n;
}
// on to the next frame; the set just closed stays as it is until the one after
void snd_frame_next(int n) {
    psg_t -= n * MCLK_SAMPLE; frac = frac + LINES * MCLK_LINE + more - n * MCLK_SAMPLE; more = slope = 0; most = (LINES * MCLK_LINE + frac) / MCLK_SAMPLE;
    cur = fm_ncmd = 0; int k = fm_cmd == cmds[0]; fm_cmd = cmds[k]; lists_begin(k);
    for (int i = 0; i < 4; i++) { s32 d = psg_over[i]; psg_over[i] = 0; change(i, d); }
    if (full_on) catch_up();
}
// The next frame's sound gets longer by so many master clocks (or shorter), evenly from its start to its end: put in at one
// place they would hold the DAC's value there and roughen voices and drums. The number of samples is even, because the N64
// plays two at a time and would leave the last one out; what is over goes on to the frame after.
void snd_stretch(s32 t) {
    s32 l = LINES * MCLK_LINE, room = (SND_MAX - 4) * MCLK_SAMPLE - l - (s32)frac; if (t > l * 3 / 20) t = l * 3 / 20;
    if (t > room) t = room;
    more = t; slope = t * 8192 / l; most = (LINES * MCLK_LINE + more + frac) / MCLK_SAMPLE & ~1; if (most > SND_MAX - 2) most = SND_MAX - 2;
}
