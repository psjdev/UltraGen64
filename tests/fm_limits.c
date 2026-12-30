// fm_limits.c: what the FM's commands may never do. First the LFO's counters after a change of rate, from every rate to every
// other and from every count, against the rule of the chip (Nuked-OPN2, OPN2_UpdateLFO()). Then frames full of changes: the
// list has to end, its samples have to add up, and one frame later the synthesis has to know the same as if there had been room.
#include <stdio.h>
#include <stdlib.h>
#include "../src/sound.c"
md_t md; extern u8 fmref_mem[]; void fmref_run(s16 *, int), fmref_reset(void);
static u32 seed = 1; static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
static void w(u32 t, int b, int r, int v) { fm_write(t, b * 2, r); fm_write(t, b * 2 + 1, v); }
static s16 out[SND_MAX * 4]; static int bad;
static void closed(const char *what) {          // ends the frame and looks at its list
    int n = snd_frame_end(), sum = 0, k = 0;
    for (; k < fm_ncmd && !(fm_cmd[k] & FMC_END); k++) if (fm_cmd[k] & FMC_RUN) { int r = fm_cmd[k] & 0xffff; if (!r || r > n) sum = 1 << 20; sum += r; }
    if (k != fm_ncmd - 1 || fm_ncmd > FM_CMDS || sum != n) { if (bad++ < 10) printf("%s: %d words, end at %d, %d of %d samples\n", what, fm_ncmd, k, sum, n); exit(1); }
    fmref_run(out, n); snd_frame_next(n);
}
int main(void) {
    md.lines = 262; int cases = 0;
    for (int en = 0; en < 2; en++) for (int from = 0; from < 8; from++) for (int to = 0; to < 8; to++) for (int at = 0; at < 110; at++) {
        snd_reset(); w(0, 0, 0xb4, 0xf7); w(0, 0, 0x22, 8 | from); int cnt = 0, q = 0, f = from, on = 1;
        for (int i = 0; i < 600; i++) {
            if (i == at) { on = en; f = to; w(i * MCLK_SAMPLE, 0, 0x22, on << 3 | f); if (!on) cnt = 0; }
            if (i == at + 40) { on = 1; w(i * MCLK_SAMPLE, 0, 0x22, 8 | f); }
            dac_run_to(i + 1);
            if ((q & lfo_len[f]) == lfo_len[f]) q = 0, cnt += on; q++; if ((q & lfo_len[f]) == lfo_len[f]) q = 0, cnt += on; cnt &= 127;
            if (cur != i + 1 || lfo.cnt != cnt || lfo.quo != q) { if (bad++ < 10) printf("LFO %d to %d (%d) at %d: after %d samples %d.%d, should be %d.%d\n", from, to, en, at, i + 1, lfo.cnt, lfo.quo, cnt, q); break; }
        }
        cases++; if (!(at % 37)) closed("LFO");
    }
    // envelopes that start over or turn around: ordered a sample at a time or a frame at a time, they have to sound the same, and
    // each shape has to do what its name says: 8 and 12 go one way again and again, 10 and 14 to and fro, 9 and 15 end silent, 11 and 13 loud
    static s16 all[2][8 * 6 * SND_MAX * 2];
    for (int each = 0; each < 2; each++) for (int shape = 0, at = 0; shape < 8; shape++) {
        snd_reset(); fmref_reset(); closed("start"); int r = 12; w(0, 0, 0xb0, 7); for (int g = 0; g < 3; g++) w(0, 0, 0x40 + g * 4, 127);
        w(0, 0, 0x30 + r, 1); w(0, 0, 0x40 + r, 0); w(0, 0, 0x50 + r, 31); w(0, 0, 0x60 + r, 18); w(0, 0, 0x70 + r, 18); w(0, 0, 0x80 + r, 0x0f); w(0, 0, 0xa4, 0x34); w(0, 0, 0xa0, 0x80); w(0, 0, 0x90 + r, 8 | shape);
        w(0, 0, 0x28, 0xf0); int ups = 0, downs = 0, was = -1;
        for (int f = 0; f < 6; f++) {
            if (each) for (int i = 1; i <= most; i++) { dac_run_to(i); int l = ssg.o[24].heard; if (was >= 0 && f) { if (l - was > 100) ups++; if (was - l > 100) downs++; } was = l; }
            int n = snd_frame_end(); if (fm_ncmd > 1500) { printf("shape %d: %d words\n", shape, fm_ncmd); bad++; } fmref_run(all[each] + at, n); snd_frame_next(n); at += 2 * n;
        }
        if (each) { static const u8 want[8] = { 1, 4, 3, 8, 2, 8, 3, 4 }; int is = (downs > 2) | (ups > 2) << 1 | (was > 1000) << 2 | (was < 30 && ups < 3 && downs < 3) << 3; if (is != want[shape]) { bad++; printf("shape %d: %d jumps up, %d down, %d at the end\n", shape, ups, downs, was); } }
    }
    if (memcmp(all[0], all[1], sizeof all[0])) bad++, printf("envelopes that start over: another sound when ordered sample by sample\n");
    static u8 state[2][FM_STATE_SIZE];
    for (int round = 0; round < 300; round++) {         // the same writes in one frame, and spread over many
        u32 ran_out = 0;        // operators with envelopes that can end while the key is down
        int n = 200 + rnd() % 6000, was = seed, resets = round % 3;
        for (int spread = 0; spread < 2; spread++) {
            seed = was; snd_reset(); fmref_reset(); closed("start");
            for (int i = 0; i < n; i++) {
                static const u8 r[8] = { 0x30, 0x40, 0x50, 0x60, 0x70, 0x80, 0xa0, 0xb0 }; int k = rnd() % 16, v = rnd() & 255, b = rnd() & 1, c = rnd() % 3, g = rnd() & 3;
                u32 t = spread ? 100 : (u64)LINES * MCLK_LINE * i / n;
                if (resets && !(rnd() % 400)) fm_write(t, -1, 0);
                if (k < 6) w(t, b, r[k] + c + g * 4, v); else if (k < 8) w(t, b, r[k] + c + g % 2 * 4, v); else if (k == 8) w(t, 0, 0x28, v); else if (k == 9) w(t, 0, 0x2b, v); else if (k == 10) w(t, 0, 0x27, v & 0xc0); else if (k == 11) w(t, b, 0x90 + c + g * 4, v), ran_out |= (v >> 3 & 1) << (g << 3 | b * 3 + c); else w(t, b, r[k % 3 + 2] + c + g * 4, v);
                if (spread && !(i % 100)) closed("spread");
            }
            closed("full"); closed("after"); memcpy(state[spread], fmref_mem, FM_STATE_SIZE);
        }
        // what registers decide: steps, total levels, connections, outputs, rates, sustain levels
        if (memcmp(state[0] + FM_INC_HI, state[1] + FM_INC_HI, 0x80) || memcmp(state[0] + FM_TL, state[1] + FM_TL, 0x40) || memcmp(state[0] + FM_FB, state[1] + FM_FB, FM_CUR - FM_FB) || memcmp(state[0] + FM_SL, state[1] + FM_SL, 32)) { if (bad++ < 10) printf("round %d: another state after a full frame\n", round); }
        for (int o = 0; o < 32; o++) if ((o & 7) < 6 && !(ran_out >> o & 1) && (state[0][FM_STATE + o] == 3) != (state[1][FM_STATE + o] == 3)) { if (bad++ < 10) printf("round %d: another key at %d\n", round, o); break; }
    }
    printf("FM limits: %d changes of the LFO, %u full frames, %d wrong\n", cases, snd_full, bad); return bad || snd_full < 50;
}
