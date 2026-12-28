// Cartridge test: serial EEPROMs by their wiring, banks above 4 MB, battery memory, controller sockets.
// WHAT picks the part (tests/cart.sh builds them all); the answers go to the start of the work memory.
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32;
#define B(a) (*(volatile u8 *)(a))
#define W(a) (*(volatile u16 *)(a))
volatile u16 vints; const u16 *hlist; u16 hnext;
struct { u32 magic; u16 done, n; u32 sum[8]; u8 r[2048]; } out __attribute__((section(".data"))) = { 0 };
static void put(u8 v) { if (out.n < sizeof out.r) out.r[out.n] = v; u32 *h = &out.sum[out.n >> 8 & 7]; *h = (*h << 5 | *h >> 27) ^ v; out.n++; }
static u32 seed = 12345; static u16 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }

#if WHAT <= 5       // 1 EA, 2 Sega, 3 Acclaim 16M, 4 Acclaim 32M, 5 Codemasters. BITS: 7, 8, 16
static u8 C = 1, D = 1;
static void set(int c, int d) {
#if WHAT == 1
    B(0x200001) = c << 6 | d << 7;
#elif WHAT == 2 || WHAT == 3
    B(0x200001) = c << 1 | d;
#elif WHAT == 4
    if (c == C) B(0x200001) = d; else if (d == D) B(0x200000) = c; else { B(0x200001) = d; B(0x200000) = c; }
#else
    B(0x300000) = c << 1 | d;
#endif
    C = c; D = d;
}
static int get(void) {
#if WHAT == 1
    return B(0x200001) >> 7;
#elif WHAT == 3
    return B(0x200001) >> 1 & 1;
#elif WHAT == 5
    return B(0x380001) >> 7;
#else
    return B(0x200001) & 1;
#endif
}
static void start(void) { set(0, 1); set(1, 1); set(1, 0); set(0, 0); }
static void stop(void) { set(0, 0); set(1, 0); set(1, 1); }
static void wr(u8 v) { for (int i = 7; i >= 0; i--) { set(0, v >> i & 1); set(1, v >> i & 1); set(0, v >> i & 1); } set(0, 1); set(1, 1); put(get()); set(0, 1); }
static u8 rd(int ack) { u8 v = 0; for (int i = 0; i < 8; i++) { set(0, 1); set(1, 1); v = v << 1 | get(); set(0, 1); } set(0, !ack); set(1, !ack); set(0, !ack); return v; }
static void at(u16 a, int r) {
    start();
    if (BITS == 7) { wr(a << 1 | r); return; }
    wr(0xa0 | (BITS == 8 ? a >> 7 & 14 : 0)); if (BITS == 16) wr(a >> 8); wr(a); if (r) { start(); wr(0xa1 | (BITS == 8 ? a >> 7 & 14 : 0)); }
}
static void part(void) {
    static const u16 as[] = { 0, 5, 0x3e, 0x7b, 0x7e, 0xfd, 0x1fe, 0x3f8, 0x7fc, 0x1ffd };
#if WHAT == 4
    W(0x200000) = 1; put(B(0x200001)); W(0x200000) = 0;     // ROM, then the EEPROM in its place
#endif
    set(1, 1);
    for (int i = 0; i < 10; i++) { u16 a = as[i] & SIZE - 1; at(a, 0); for (int k = 0; k < 7; k++) wr(a * 7 + k * 29 + 1); stop(); }
    for (int i = 0; i < 10; i++) { at(as[i] & SIZE - 1, 1); for (int k = 0; k < 9; k++) put(rd(k < 8)); stop(); }
    if (BITS != 7) { start(); wr(0xa1); for (int k = 0; k < 5; k++) put(rd(k < 4)); stop(); }       // from where it stands
    at(3, 0); wr(0x55); for (int i = 0; i < 4; i++) { set(0, i & 1); set(1, i & 1); } stop();        // half a byte doesn't count
    at(0, 1); for (int k = 0; k < 200; k++) put(rd(k < 199)); stop();
#ifdef FUZZ      // states no game brings about; Genesis Plus GX itself isn't right about all of them
    for (int i = 0; i < 1500; i++) { u16 v = rnd(); int c = C, d = D; if (v & 3) c ^= 1; else d ^= 1; if ((v & 0x70) == 0 || !c) d = v >> 8 & 1; if (c == C && d == D) continue; if (c != C && d != D && c) set(C, d); set(c, d); put(get()); }
    stop(); at(0, 1); for (int k = 0; k < 128; k++) put(rd(k < 127)); stop();
#endif
}
#elif WHAT == 6     // banks: each 512 KB has its number and a function that returns it
typedef u16 fn(void);
static void part(void) {
    out.magic = 0x42454e43;
    for (int w = 0; w < 8; w++) { put(B(0x7ff00 + ((u32)w << 19))); put(((fn *)(0x7ff10 + ((u32)w << 19)))()); }
    for (int i = 0; i < 300; i++) {
        int w = 1 + rnd() % 7, v = rnd() % PAGES; B(0xa130f1 + w * 2) = v;
        put(B(0x7ff00 + ((u32)w << 19))); put(((fn *)(0x7ff10 + ((u32)w << 19)))()); int k = rnd() & 7; put(W(0x7ff00 + ((u32)k << 19)) >> 8); put(((fn *)(0x7ff10 + ((u32)k << 19)))());
    }
}
#elif WHAT == 7     // battery memory
static void part(void) {
    put(B(0x200001)); B(0xa130f1) = 1; for (int i = 0; i < 40; i++) B(0x200001 + i * 2) = i * 7 + 3; for (int i = 0; i < 40; i++) put(B(0x200001 + i * 2));
    B(0xa130f1) = 0; for (int i = 0; i < 40; i++) put(B(0x200001 + i * 2)); B(0x200001) = 0x99; B(0xa130f1) = 1; for (int i = 0; i < 40; i++) put(B(0x200001 + i * 2));
    put(B(0x203fff)); B(0x203fff) = 0x77; put(B(0x203fff)); put(W(0x203ffe));
}
#else               // 8: controllers. Lines go up and down at random and in the usual order
static void part(void) {
    volatile u8 *io = (volatile u8 *)0xa10003; put(B(0xa10001));
    for (int i = 0; i < 6; i++) put(io[i * 2]);
    for (int p = 0; p < 2; p++) { io[6 + p * 2] = 0x40; for (int i = 0; i < 9; i++) { io[p * 2] = i & 1 ? 0 : 0x40; __asm__ volatile("nop\nnop\nnop"); put(io[p * 2]); } for (volatile int i = 0; i < 3000; i++) ; }
    // Team Player: TH up, then down, then TR up and down
    for (int p = 0; p < 2; p++) { io[6 + p * 2] = 0x60; io[p * 2] = 0x60; put(io[p * 2]); io[p * 2] = 0x20; put(io[p * 2]); for (int i = 0; i < 19; i++) { io[p * 2] = i & 1 ? 0x20 : 0; put(io[p * 2]); } io[p * 2] = 0x60; put(io[p * 2]); for (volatile int i = 0; i < 3000; i++) ; }
    // EA: port 2 picks, port 1 reads
    io[6] = 0x40; io[8] = 0x7f; for (int k = 0; k < 8; k++) { io[2] = k << 4 | 0xc; for (int i = 0; i < 9; i++) { io[0] = i & 1 ? 0 : 0x40; __asm__ volatile("nop\nnop\nnop"); put(io[0]); } for (volatile int i = 0; i < 3000; i++) ; }
#ifdef CODEM
    for (int i = 0; i < 10; i++) { W(0x38fffe) = i & 1; put(B(0x38fffe)); put(B(0x38ffff) & 0x7f); }
#endif
}
#endif
int main(void) {
    W(0xc00004) = 0x8004; W(0xc00004) = 0x8164;
    for (volatile long i = 0; i < 4000; i++) ;
    part(); out.magic = 0x42454e43; out.done = 1; for (;;) ;
}
