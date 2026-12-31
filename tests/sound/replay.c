// Plays a log of sound writes (log.c) into Nuked-OPN2 and Nuked-PSG, which follow the chips clock by clock, and into our own sound.
// usage: replay LOG LINES OUT. OUT gets six floats a sample at the FM chip's rate: Nuked FM left, right, Nuked PSG, then ours.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/md.h"
#include "../../src/fm_tables.h"
#include "ym3438.h"
#include "ympsg.h"
md_t md; static u32 (*w)[3]; static int nw, frames; static float (*out)[6]; static int n;
static void ours(int psg, int at) {
    static s16 o[2400]; int i = 0, k = 0; snd_reset(); fmref_reset();
    for (int f = 0; f < frames; f++) {
        for (; i < nw && w[i][0] == f; i++) { int p = w[i][2] >> 8; if (p == 7) { if (!psg) fm_reset(w[i][1]); } else if (p == 4) { if (psg) psg_write(w[i][1], w[i][2] & 255); } else if (!psg) fm_write(w[i][1], p, w[i][2] & 255); }
        int m = snd_frame_end(); snd_expand(m); fmref_run(o, m); snd_frame_next(m);
        for (int s = 0; s < m && k < n; s++, k++) { out[k][at] = o[2 * s]; if (!psg) out[k][at + 1] = o[2 * s + 1]; }
    }
}
int main(int c, char **v) {
    FILE *f = fopen(v[1], "rb"); if (!f) return 1; fseek(f, 0, 2); nw = ftell(f) / 12; rewind(f); w = malloc(nw * 12); nw = fread(w, 12, nw, f); fclose(f);
    md.lines = atoi(v[2]); u32 len = md.lines * 3420; frames = nw ? w[nw - 1][0] + 1 : 0; n = (unsigned long long)frames * len / 1008; out = calloc(n, 24);
    static ym3438_t fm; OPN2_SetChipType(ym3438_mode_ym2612); OPN2_Reset(&fm);
    int i = 0; unsigned long long last = 0;
    for (int s = 0; s < n; s++) for (int k = 0; k < 24; k++) {          // one write at a time, two clocks of the chip apart at least
        unsigned long long t = s * 24ull + k; Bit16s b[2];
        for (; i < nw && (w[i][2] >> 8 == 4 || (w[i][0] * (unsigned long long)len + w[i][1]) / 42 <= t && t >= last + 2); i++) { int p = w[i][2] >> 8; if (p == 4) continue; if (p == 7) OPN2_Reset(&fm); else OPN2_Write(&fm, p, w[i][2] & 255); last = t; i++; break; }
        OPN2_Clock(&fm, b); out[s][0] += b[0] * (FM_GAIN / 3.f); out[s][1] += b[1] * (FM_GAIN / 3.f);
    }
    static ympsg_t psg; YMPSG_Init(&psg); for (int k = 0; k < 4; k++) YMPSG_Write(&psg, 0x9f | k << 5), YMPSG_Clock(&psg), YMPSG_Clock(&psg);
    i = 0; double at = 0; unsigned long long k = 0, free = 0;                     // the mean of all its clocks (15 master clocks) within a sample
    for (int s = 0; s < n; s++) {
        double sum = 0; unsigned long long a = s * 1008ull, e = a + 1008;
        while (k * 15 < e) { while (i < nw && (w[i][2] >> 8 != 4 || w[i][0] * (unsigned long long)len + w[i][1] <= k * 15)) { if (w[i][2] >> 8 == 4) { if (k < free) break; YMPSG_Write(&psg, w[i][2]); free = k + 32; i++; break; } i++; }
            YMPSG_Clock(&psg); at = YMPSG_GetOutput(&psg); sum += at; k++; }
        out[s][2] = sum / 67.2 * 1840 * FM_GAIN / 14;
    }
    ours(0, 3); ours(1, 5);
    f = fopen(v[3], "wb"); fwrite(out, 24, n, f); fclose(f); return 0;
}
