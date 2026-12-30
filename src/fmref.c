// FM synthesis in C, step for step what the RSP does (rsp/rsp_fm.S). For tests on the PC.
#include <string.h>
#include "md.h"
#include "fm.h"
#include "fm_tables.h"
#define mem fmref_mem
u8 mem[0x400];
#define H(a) (*(u16 *)(mem + (a)))
#define HS(a) (*(s16 *)(mem + (a)))
extern u32 fm_ran; void fmref_reset(void) { memset(mem, 0, sizeof mem); fm_ran = 0; }

static void eg_tick(void) {
    int cnt = H(FM_EGCNT) = (H(FM_EGCNT) + 1) & 0xfff; if (!cnt) cnt = H(FM_EGCNT) = 1;
    int tz = __builtin_ctz(cnt), row = tz ? tz + 1 : (cnt & 3) == 3; if (row > 13) row = 13;
    for (int g = 0; g < 4; g++) for (int c = 0; c < 6; c++) {
        int o = g << 3 | c, a = g * 16 + c * 2, m = fm_egrow[row][mem[FM_CUR + o]], lv = HS(FM_LEVEL + a), st = mem[FM_STATE + o];
        if (!m) continue;
        if (st == 0) { lv += (~lv * m) >> 5; if (lv <= 0) { lv = 0; st = mem[FM_SL + o] ? 1 : 2; } }
        else {
            lv += m >> 1; if (st == 1 && lv >> 4 == mem[FM_SL + o]) st = 2;
            if (lv >= 0x3f0) lv = 0x3ff;
        }
        H(FM_LEVEL + a) = lv;
        if (st != mem[FM_STATE + o]) { mem[FM_STATE + o] = st; mem[FM_CUR + o] = mem[FM_RATE + (st << 5 | o)]; }
    }
}
static int sat(int v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
static int op(int g, int c, int mod) {
    int a = g * 16 + c * 2; u32 ph = H(FM_PH_HI + a) << 16 | H(FM_PH_LO + a);
    int p = (ph >> 20) + mod, l = fm_logsin[p & 0x1ff] + H(FM_ENV + a);
    int v = (fm_exp[l & 0xff] << 1) * (l >> 8 > 15 ? 0 : 0x8000 >> (l >> 8)) >> 16;
    ph += H(FM_INC_HI + a) << 16 | H(FM_INC_LO + a); ph &= 0x3fffffff; H(FM_PH_HI + a) = ph >> 16; H(FM_PH_LO + a) = ph;
    return p & 0x200 ? -v : v;
}
static void env(void) {
    for (int i = 0; i < 64; i += 2) { int e = H(FM_LEVEL + i) + H(FM_TL + i); H(FM_ENV + i) = (e > 0x3ff ? 0x3ff : e) << 2; }
}
void fmref_run(s16 *out, int total) {
    int at = 0;
    for (u32 *q = fm_cmd; !(*q & FMC_END); q++) {
        u32 c = *q;
        if (c & FMC_RUN) {
            env();
            for (int n = c & 0xffff; n--; at++) {
                int l = 0, r = 0;
                for (int ch = 0; ch < 6; ch++) {
                    int k = ch * 2, o1 = HS(FM_OUT1 + k), o1b = HS(FM_OUT1 + 16 + k), o2 = HS(FM_OUT2 + k);
                    #define M(m, v) ((s16)H(m + k) & (v))
                    int s1 = op(0, ch, (o1 + o1b) * H(FM_FB + k) >> 16);
                    int s3 = op(1, ch, (M(FM_M3_1, o1) + M(FM_M3_2, o2)) >> 1);
                    int s2 = op(2, ch, M(FM_M2_1, s1) >> 1);
                    int s4 = op(3, ch, (M(FM_M4_1, s1) + M(FM_M4_2, o2) + M(FM_M4_3, s3)) >> 1);
                    H(FM_OUT1 + 16 + k) = o1; H(FM_OUT1 + k) = s1; H(FM_OUT2 + k) = s2;
                    #define Q(x) (((x) & ~31) * 4)
                    int s = sat(sat(sat(M(FM_C1, Q(s1)) + M(FM_C3, Q(s3))) + M(FM_C2, Q(s2))) + Q(s4));
                    if (H(FM_DACEN + k)) s = fm_stream[2 * at];
                    s >>= 7;
                    int lo = s < 0 ? -4 : 4, v = s < 0 ? s - 3 : s + 4;
                    l += H(FM_PANL + k) ? v : lo; r += H(FM_PANR + k) ? v : lo;
                }
                if (at < total) { int p = fm_stream[2 * at + 1]; out[2 * at] = sat(l * FM_GAIN + p); out[2 * at + 1] = sat(r * FM_GAIN + p); }
                if (++H(FM_EGCNT + 2) == 3) { H(FM_EGCNT + 2) = 0; eg_tick(); env(); }
            }
        } else if (c & FMC_RELOAD) { int o = c & 31; mem[FM_CUR + o] = mem[FM_RATE + (mem[FM_STATE + o] << 5 | o)]; }
        else if (c & FMC_BYTE) mem[c >> 16 & 0xfff] = c; else H(c >> 16 & 0xfff) = c;
    }
}
