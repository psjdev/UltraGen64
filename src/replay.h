// Recordings (src/replay.c, tests/host.c, tools/pack.py). A head of 64 bytes, big-endian: 'PLAY', the number of pictures, the game's
// checksum from its own header (0x18c, four bytes), 0, the check at the end, 12 bytes 0, the game file's SHA-256. Then two bytes a
// picture: the second controller's buttons and the first one's, as the Genesis has them (bits 0 to 7: up, down, left, right, B, C, A, start).
#include <string.h>
#define REPLAY_MAGIC 0x504c4159
#define REPLAY_HEAD 64
#define REPLAY_FIRST 2166136261u
// A piece of the game's memory after every picture, another each time: 256 pictures cover all of it. What lies below the stack pointer
// is left out: an interrupt leaves there which instruction of a waiting loop it came at, and that isn't the same in every build.
static inline u32 replay_check(u32 h, u32 n, const u8 *ram, u32 sp) {
    const u8 *p = ram + (n & 255) * 256; for (int i = 0; i < 256; i += 4) { u32 w; if ((sp - 1 - (n & 255) * 256 - i & 0xffff) < 256) continue; memcpy(&w, __builtin_assume_aligned(p + i, 4), 4);
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
        w = __builtin_bswap32(w);
#endif
        h = (h ^ w) * 16777619u; } return h;
}
