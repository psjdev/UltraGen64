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
    static u8 state[2][FM_STATE_SIZE];
    for (int round = 0; round < 300; round++) {         // the same writes in one frame, and spread over many
        int n = 200 + rnd() % 6000, was = seed, resets = round % 3;
        for (int spread = 0; spread < 2; spread++) {
            seed = was; snd_reset(); fmref_reset(); closed("start");
            for (int i = 0; i < n; i++) {
                static const u8 r[8] = { 0x30, 0x40, 0x50, 0x60, 0x70, 0x80, 0xa0, 0xb0 }; int k = rnd() % 16, v = rnd() & 255, b = rnd() & 1, c = rnd() % 3, g = rnd() & 3;
                u32 t = spread ? 100 : (u64)LINES * MCLK_LINE * i / n;
                if (resets && !(rnd() % 400)) fm_write(t, -1, 0);
                if (k < 6) w(t, b, r[k] + c + g * 4, v); else if (k < 8) w(t, b, r[k] + c + g % 2 * 4, v); else if (k == 8) w(t, 0, 0x28, v); else if (k == 9) w(t, 0, 0x2b, v); else if (k == 10) w(t, 0, 0x27, v & 0xc0); else w(t, b, r[k % 3 + 2] + c + g * 4, v);
                if (spread && !(i % 100)) closed("spread");
            }
            closed("full"); closed("after"); memcpy(state[spread], fmref_mem, FM_STATE_SIZE);
        }
        // what registers decide: steps, total levels, connections, outputs, rates, sustain levels
        if (memcmp(state[0] + FM_INC_HI, state[1] + FM_INC_HI, 0x80) || memcmp(state[0] + FM_TL, state[1] + FM_TL, 0x40) || memcmp(state[0] + FM_FB, state[1] + FM_FB, FM_CUR - FM_FB) || memcmp(state[0] + FM_SL, state[1] + FM_SL, 32)) { if (bad++ < 10) printf("round %d: another state after a full frame\n", round); }
        for (int o = 0; o < 32; o++) if ((o & 7) < 6 && (state[0][FM_STATE + o] == 3) != (state[1][FM_STATE + o] == 3)) { if (bad++ < 10) printf("round %d: another key at %d\n", round, o); break; }
    }
    printf("FM limits: %d changes of the LFO, %u full frames, %d wrong\n", cases, snd_full, bad); return bad || snd_full < 50;
}
