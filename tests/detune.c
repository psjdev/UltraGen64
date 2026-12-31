// The FM chip's detune: src/sound.c's step of a tone, detuned less plain, against the table in the chip's manual, for every key code,
// setting and octave. (Up to v0.2.6 settings 2, 3, 6 and 7 had the small steps of 1 and 5, and no test tone used them.)
#include <stdio.h>
#include "../src/md.h"
#include "../src/fm.h"
md_t md; extern u8 fmref_mem[];
static const u8 want[4][32] = { { 0 },
    { 0,0,0,0,1,1,1,1,1,1,1,1,2,2,2,2,2,3,3,3,4,4,4,5,5,6,6,7,8,8,8,8 },
    { 1,1,1,1,2,2,2,2,2,3,3,3,4,4,4,5,5,6,6,7,8,8,9,10,11,12,13,14,16,16,16,16 },
    { 2,2,2,2,2,3,3,3,4,4,4,5,5,6,6,7,8,8,9,10,11,12,13,14,16,17,19,20,22,22,22,22 } };
static void wr(int r, int v) { fm_write(0, 0, r); fm_write(0, 1, v); }
static int step(int dt, int kc) {
    static const int fn[4] = { 0x300, 0x380, 0x400, 0x480 }; static s16 out[2400]; int f = fn[kc & 3];
    wr(0x30, dt << 4 | 1); wr(0xa4, kc >> 2 << 3 | f >> 8); wr(0xa0, f & 255); int n = snd_frame_end(); snd_expand(n); fmref_run(out, n); snd_frame_next(n);
    return (*(u16 *)(fmref_mem + FM_INC_HI) << 16 | *(u16 *)(fmref_mem + FM_INC_LO)) >> 10;
}
int main(void) {
    int bad = 0; md.lines = 262; snd_reset(); fmref_reset();
    for (int kc = 0; kc < 32; kc++) for (int dt = 1; dt < 8; dt++) {
        int d = step(dt, kc) - step(0, kc), w = dt & 4 ? -want[dt & 3][kc] : want[dt & 3][kc]; if (d != w) { if (bad++ < 5) printf("detune %d at key code %d: %d, should be %d\n", dt, kc, d, w); }
    }
    printf("FM detune: %d wrong of 224\n", bad); return bad > 0;
}
