// Writes VR4300 instructions at cp, which the file that includes this defines.
enum { ZR = 0, AT = 1, V0 = 2, V1 = 3, A0 = 4 };
static inline void w(u32 x) { *cp++ = x; }
#define RT(f, rd, rs, rt) w((rs) << 21 | (rt) << 16 | (rd) << 11 | (f))
#define SH(f, rd, rt, sa) w((rt) << 16 | (rd) << 11 | (sa) << 6 | (f))
#define IT(op, rt, rs, im) w((u32)(op) << 26 | (rs) << 21 | (rt) << 16 | ((im) & 0xffff))
#define nop() w(0)
#define addu(d, s, t) RT(0x21, d, s, t)
#define subu(d, s, t) RT(0x23, d, s, t)
#define and_(d, s, t) RT(0x24, d, s, t)
#define or_(d, s, t)  RT(0x25, d, s, t)
#define xor_(d, s, t) RT(0x26, d, s, t)
#define nor(d, s, t)  RT(0x27, d, s, t)
#define slt(d, s, t)  RT(0x2a, d, s, t)
#define sltu(d, s, t) RT(0x2b, d, s, t)
#define sll(d, t, n)  SH(0x00, d, t, n)
#define srl(d, t, n)  SH(0x02, d, t, n)
#define sra(d, t, n)  SH(0x03, d, t, n)
#define dsll(d, t, n) SH(0x38, d, t, n)
#define dsrl32(d, t, n) SH(0x3e, d, t, n)
#define dsll32(d, t, n) SH(0x3c, d, t, n)
#define dsrl(d, t, n) SH(0x3a, d, t, n)
#define sllv(d, t, s) RT(0x04, d, s, t)
#define srlv(d, t, s) RT(0x06, d, s, t)
#define dsllv(d, t, s) RT(0x14, d, s, t)
#define dsrlv(d, t, s) RT(0x16, d, s, t)
#define dsrav(d, t, s) RT(0x17, d, s, t)
#define addiu(t, s, i) IT(9, t, s, i)
#define slti(t, s, i) IT(10, t, s, i)
#define sltiu(t, s, i) IT(11, t, s, i)
#define andi(t, s, i) IT(12, t, s, i)
#define ori(t, s, i)  IT(13, t, s, i)
#define xori(t, s, i) IT(14, t, s, i)
#define lui(t, i)     IT(15, t, 0, i)
#define move(d, s) do { if ((d) != (s)) or_(d, s, ZR); } while (0)
enum { LB = 0x20, LH = 0x21, LWL = 0x22, LW = 0x23, LBU = 0x24, LHU = 0x25, LWR = 0x26, SB = 0x28, SH_ = 0x29, SWL = 0x2a, SW = 0x2b, SWR = 0x2e };
static void jmp(void *t) { w(2u << 26 | ((u32)t >> 2 & 0x3ffffff)); }
static void jal(void *t) { w(3u << 26 | ((u32)t >> 2 & 0x3ffffff)); }
static void li(int r, u32 v) {
    s32 s = v;
    if (s >= -32768 && s < 32768) addiu(r, ZR, v);
    else if (v < 65536) ori(r, ZR, v);
    else { lui(r, v >> 16); if (v & 0xffff) ori(r, r, v); }
}
// branches: op/rs/rt words with the offset filled in later
#define BEQ(s, t) (4u << 26 | (s) << 21 | (t) << 16)
#define BNE(s, t) (5u << 26 | (s) << 21 | (t) << 16)
#define BLEZ(s) (6u << 26 | (s) << 21)
#define BGTZ(s) (7u << 26 | (s) << 21)
#define BLTZ(s) (1u << 26 | (s) << 21)
#define BGEZ(s) (1u << 26 | (s) << 21 | 1 << 16)
static u32 inv(u32 b) {
    switch (b >> 26) { case 4: case 5: case 6: case 7: return b ^ 1u << 26; default: return b ^ 1 << 16; }
}
static u32 *last_label;        // the last place in the code that a branch leads to
static void patch(u32 *at, u32 *to) { last_label = to; *at = (*at & 0xffff0000) | ((to - at - 1) & 0xffff); }

