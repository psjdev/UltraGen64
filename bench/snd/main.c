// Sound test: one thing at a time, 8 frames each, written by the 68000 alone. For comparing emulators' chips.
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32;
#define CTRL (*(volatile u16 *)0xc00004)
#define PSG (*(volatile u8 *)0xc00011)
#define YM ((volatile u8 *)0xa04000)
volatile u16 vints; const u16 *hlist; u16 hnext;
struct { u32 magic; u16 part, frame; } out __attribute__((section(".data"))) = { 0 };
static void w(int p, int r, int v) { while (YM[0] & 0x80) ; YM[p * 2] = r; __asm__ volatile("nop\n nop\n nop\n nop"); YM[p * 2 + 1] = v; for (volatile u16 i = 0; i < 6; i++) ; }
static void frames(int n) { while (n--) { while (CTRL & 8) ; while (!(CTRL & 8)) ; out.frame++; } }
static void psg(int c, int per, int vol) { PSG = 0x80 | c << 5 | (per & 15); if (c < 3) PSG = per >> 4; PSG = 0x90 | c << 5 | vol; }
static void voice(int ch, int alg, const u8 *o) {       // o: DT/MUL TL RS/AR AM/D1R D2R SL/RR for each of the four, in the chip's order
    int p = ch > 2, k = p ? ch - 3 : ch; for (int s = 0; s < 4; s++) for (int r = 0; r < 6; r++) w(p, 0x30 + r * 16 + s * 4 + k, *o++);
    for (int s = 0; s < 4; s++) w(p, 0x90 + s * 4 + k, 0); w(p, 0xb0 + k, alg); w(p, 0xb4 + k, 0xc0);
}
static void note(int ch, int blk, int fn, int on) { int p = ch > 2, k = p ? ch - 3 : ch; w(p, 0xa4 + k, blk << 3 | fn >> 8); w(p, 0xa0 + k, fn); w(0, 0x28, (on ? 0xf0 : 0) | p << 2 | k); }
static const u8 sine1[24] = { 1,127,31,0,0,15, 1,127,31,0,0,15, 1,127,31,0,0,15, 1,0,31,0,0,15 };
static const u8 rich[24] = { 0x71,28,0x5f,8,4,0x27, 0x13,38,0x9f,10,3,0x37, 0x31,24,0x5f,9,4,0x47, 0x01,4,0x9f,7,5,0x17 };
int main(void) {
    *(volatile u16 *)0xa11100 = 0x100; *(volatile u16 *)0xa11200 = 0x100; while (*(volatile u16 *)0xa11100 & 0x100) ;
    CTRL = 0x8004; CTRL = 0x8164; CTRL = 0x8c81; CTRL = 0x8f02; CTRL = 0x8700; out.magic = 0x42454e43;
    for (int i = 0; i < 4; i++) PSG = 0x9f | i << 5;
    w(0, 0x22, 0); w(0, 0x27, 0); w(0, 0x2b, 0); for (int c = 0; c < 6; c++) note(c, 0, 0, 0);
    for (;;) {
        frames(1); psg(0, 254, 0); frames(8); psg(0, 254, 15); out.part++;                       // 1 square wave
        PSG = 0xe5; PSG = 0xf0; frames(8); PSG = 0xff; out.part++;                                // 2 white noise
        voice(0, 7, sine1); note(0, 4, 0x43a, 1); frames(8); note(0, 4, 0x43a, 0); out.part++;    // 3 one operator
        voice(1, 0x22, rich); note(1, 4, 0x26a, 1); frames(8); note(1, 4, 0x26a, 0); out.part++;  // 4 all four, feedback, envelopes
        static const u16 fn[6] = { 0x26a, 0x30a, 0x39f, 0x269, 0x30c, 0x3a4 }; w(0, 0x22, 0x0b);
        for (int c = 0; c < 6; c++) { voice(c, 0x1a + c, rich); w(c > 2, 0xb4 + (c > 2 ? c - 3 : c), 0xc0 | c); note(c, 3 + (c >> 1), fn[c], 1); }
        frames(8); for (int c = 0; c < 6; c++) note(c, 3, fn[c], 0); w(0, 0x22, 0); out.part++;   // 5 six voices with vibrato
        for (int c = 0; c < 3; c++) psg(c, 100 + c * 77, 2 + c * 4); PSG = 0xe4; PSG = 0xf4; frames(8); for (int i = 0; i < 4; i++) PSG = 0x9f | i << 5; out.part++;   // 6 the whole tone generator
    }
}
