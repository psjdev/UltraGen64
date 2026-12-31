// Plays a log of FM writes (frame time part reg value, one a line) [block size, lines] into Nuked-OPN2 and into our model, and compares by blocks.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/md.h"
#include "../src/fm_tables.h"
#include "ym3438.h"
static ym3438_t chip; static s16 mine[4000000]; static int nl[2000000], nn, nm, acc, sub;
static void clk(void) { Bit16s b[2]; OPN2_Clock(&chip, b); acc += b[0]; if (++sub == 24) { sub = 0; nl[nn++] = acc; acc = 0; } }
int main(int c, char **v) {
    FILE *f = fopen(v[1], "r"); int W = c > 2 ? atoi(v[2]) : 1000; char l[200]; int fr = 0; unsigned long long cy = 0;
    OPN2_SetChipType(ym3438_mode_ym2612); OPN2_Reset(&chip); md.lines = c > 3 ? atoi(v[3]) : 262; snd_reset(); fmref_reset();
    #define TO(T) while (cy < (T)) { clk(); cy++; }
    while (1) {
        int F, t, p, r, x, ok = fgets(l, 200, f) && sscanf(l, "wr f%d %d s%*d %x:%x=%x", &F, &t, &p, &r, &x) == 5; if (!ok) F = fr + 20;
        while (fr < F) { int n = snd_frame_end(); snd_expand(n); fmref_run(mine + 2 * nm, n); nm += n; snd_frame_next(n); fr++; }
        if (!ok) break;
        unsigned long long T = ((unsigned long long)F * LINES * 3420 + t) / 42;
        fm_write(t, p * 2, r); fm_write(t, p * 2 + 1, x); TO(T); OPN2_Write(&chip, p * 2, r); clk(); cy++; clk(); cy++; OPN2_Write(&chip, p * 2 + 1, x); 
    }
    TO((unsigned long long)nm * 24);
    for (int i = 5 * 889; i + W < nm; i += W) {
        double be = 1e30, s = 0; int bl = 0; for (int k = i; k < i + W; k++) s += nl[k] * (double)nl[k] / 9;
        for (int g = -8; g <= 8; g++) { double e = 0; for (int k = i; k < i + W; k++) { double d = nl[k + g] / 3.0 - mine[2 * k] / (double)FM_GAIN; e += d * d; } if (e < be) be = e, bl = g; }
        if (s) printf("frame %.1f lag %d error/signal %.5f\n", i / 889.0, bl, be / s);
    }
}
