// Bus test: what the 68000 and the Z80 lose to each other and to interrupts. Counts loops per frame, 3 frames a case.
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32;
#define CTRL (*(volatile u16 *)0xc00004)
#define ZR ((volatile u8 *)0xa00000)
volatile u16 vints; const u16 *hlist; u16 hnext;
struct { u32 magic; u16 part, frame; u16 r[16][2]; } out __attribute__((section(".data"))) = { 0 };
static const u8 zc[] = { 0x21, 0, 0, 0x3a, 0, 0x10, 0x23, 0x22, 0, 1, 0x18, 0xf7 };    // ld hl,0; l: ld a,(1000h); inc hl; ld (100h),hl; jr l
static void zbus(int on) { *(volatile u16 *)0xa11100 = on ? 0x100 : 0; if (on) while (*(volatile u16 *)0xa11100 & 0x100) ; }
static void z80(int hi) {      // 0 stopped, else the page it reads
    *(volatile u16 *)0xa11200 = 0x100; zbus(1); if (!hi) return; for (int i = 0; i < 12; i++) ZR[i] = zc[i]; ZR[5] = hi; ZR[0x100] = ZR[0x101] = 0;
    *(volatile u16 *)0xa11200 = 0; for (volatile int i = 0; i < 8; i++) ; zbus(0); *(volatile u16 *)0xa11200 = 0x100;
}
static u16 count(void) {        // loops from one blank's start to the next's
    u32 n = 0; __asm__ volatile("lea 0xc00004,%%a0\n1: btst #3,1(%%a0)\n bne.s 1b\n2: btst #3,1(%%a0)\n beq.s 2b\n3: addq.l #1,%0\n btst #3,1(%%a0)\n bne.s 3b\n4: addq.l #1,%0\n btst #3,1(%%a0)\n beq.s 4b" : "+d"(n) : : "a0", "cc"); return n;
}
static void go(int hi) { z80(hi); if (hi) { zbus(1); ZR[0x100] = 0; zbus(0); } u16 a = 0, b = 0; if (hi) { zbus(1); a = ZR[0x100] | ZR[0x101] << 8; zbus(0); } u16 n = count(); if (hi) { zbus(1); b = ZR[0x100] | ZR[0x101] << 8; zbus(0); } out.r[out.part][0] = n; out.r[out.part++][1] = b - a; }
int main(void) {
    CTRL = 0x8004; CTRL = 0x8164; CTRL = 0x8c81; CTRL = 0x8f02; CTRL = 0x8700; CTRL = 0x8aff; out.magic = 0x42454e43; z80(0); vints = 0;
    go(0); go(0x10); go(0x80);
    // line interrupts: none, then 1 in 4 lines
    hlist = 0; __asm__ volatile("move.w #0x2300, %%sr" : : : "cc"); go(0); CTRL = 0x8a03; CTRL = 0x8014; go(0); go(0x80); CTRL = 0x8004;
    __asm__ volatile("move.w #0x2700, %%sr" : : : "cc"); out.frame = 1; for (;;) ;
}
