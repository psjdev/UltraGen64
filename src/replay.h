// Recordings (src/replay.c, tests/host.c, tools/pack.py). A head of 64 bytes, big-endian: 'PLAY', the number of pictures, the game's
// checksum from its own header (0x18c, four bytes), 0, the check at the end, 12 bytes 0, the game file's SHA-256. Then two bytes a
// picture: the second controller's buttons and the first one's, as the Genesis has them (bits 0 to 7: up, down, left, right, B, C, A, start).
#include <string.h>
#define REPLAY_MAGIC 0x504c4159
#define REPLAY_HEAD 64
#define REPLAY_FIRST 2166136261u
// A piece of the game's memory after every picture, another each time: 256 pictures cover all of it. An interrupt pushes the address of
// the instruction it came at, and in a waiting loop that isn't the same one in every build. So what lies below the stack pointer is
// left out, and right above it what may be an address in the game file.
static inline u32 replay_half(const u8 *ram, u32 a) { return ram[a & 0xffff] << 8 | ram[(a + 1) & 0xffff]; }
static inline int replay_code(const u8 *ram, u32 a, u32 size) { u32 v = replay_half(ram, a) << 16 | replay_half(ram, a + 2); return v >= 0x200 && v < size && !(v & 1); }
static inline u32 replay_check(u32 h, u32 n, const u8 *ram, u32 sp, u32 size) {
    u32 at = (n & 255) * 256, near = (sp + 96 - at & 0xffff) < 256 + 96 + 256;      // is any of it from 256 below the stack pointer to 96 above?
    for (u32 a = at; a < at + 256; a += 4) {
        u32 w; memcpy(&w, __builtin_assume_aligned(ram + a, 4), 4);
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
        w = __builtin_bswap32(w);
#endif
        if (near) for (int i = 0; i < 4; i += 2) { u32 b = a + i, up = b - sp & 0xffff; if (up >= 0xff00 || (up < 96 && (replay_code(ram, b, size) || replay_code(ram, b - 2, size)))) w &= i ? 0xffff0000 : 0xffff; }
        h = (h ^ w) * 16777619u;
    }
    return h;
}
