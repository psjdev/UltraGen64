// Recordings (src/replay.c, tests/host.c, tools/pack.py), all of it big-endian. A head of 64 bytes: 'PLAY', the number of pictures, the
// game's checksum from its own header (0x18c, four bytes), four bytes that tools/pack.py fills in for a long recording (where in the ROM the
// whole of it lies, if not here), 16 bytes 0, the game file's SHA-256. Then two bytes a picture: the second controller's buttons and the first
// one's, as the Genesis has them (bits 0 to 7: up, down, left, right, B, C, A, start). Then two bytes
// for every eighth picture, a check of the game's memory.
extern u8 replay_on;          // one is being played on the console
#define REPLAY_MAGIC 0x504c4159
#define REPLAY_HEAD 64
#define REPLAY_FIRST 2166136261u
#define REPLAY_EVERY 8
// 256 bytes of the game's memory after every picture, another piece each time: 256 pictures cover all of it. A check stands for eight pieces
// and begins afresh, because now and then one is different in a good play too: a picture can end in the middle of a routine, or an interrupt
// come in a waiting loop, and translated code doesn't stop at quite the same instruction as the interpreter.
static inline u32 replay_check(u32 h, u32 n, const u8 *ram) {
    const u32 *p = (const u32 *)(ram + (n & 255) * 256); if (n % REPLAY_EVERY == 0) h = REPLAY_FIRST;
    for (int i = 0; i < 64; i++) { u32 w = p[i];
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
        w = __builtin_bswap32(w);
#endif
        h = (h ^ w) * 16777619u; }
    return h;
}
#define REPLAY_BITS(h) (((h) >> 16 ^ (h)) & 0xffff)
// The same play: at least 96 of 100 checks, and of the last 32, which go over the whole memory once, all but two. So one of the 32 pieces may
// differ for long: Sonic & Knuckles unpacks in the background and keeps there where an interrupt stopped it, which is never quite the same.
static inline int replay_same(u32 same, u32 all, u32 last) { return all >= 32 && same * 25 >= all * 24 && last >= 30; }
