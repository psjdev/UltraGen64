"""slowcode.py: writes build/slowcode.s, the large amounts of 68000 code that the slowdown scenes (slow.c) need. Games have hundreds of
routines that run once a frame, and each new scene brings more. These are random, from a fixed seed. Each works on 64 words in RAM: a0
points to them, and d0 to d3 hold what the last routine left, so the checksum at the end shows whether every one of them ran correctly."""
import random
rnd = random.Random(60); out = []; o = out.append
COND = ['eq', 'ne', 'mi', 'pl', 'cs', 'cc', 'ge', 'lt', 'gt', 'le', 'hi', 'ls']
def at(): return rnd.randrange(0, 60) * 2
def line(label):
    a, b = rnd.sample(range(4), 2); r = rnd.random()
    if r < .16: o(f' move.w {at()}(%a0), %d{a}')
    elif r < .30: o(f' move.w %d{a}, {at()}(%a0)')
    elif r < .38: o(f' add.w {at()}(%a0), %d{a}')
    elif r < .46: o(f' add.w %d{a}, {at()}(%a0)')
    elif r < .54: o(f' {rnd.choice(["add", "sub", "and", "or"])}.{rnd.choice("wl")} %d{a}, %d{b}')
    elif r < .60: o(f' eor.w %d{a}, %d{b}')
    elif r < .66: o(f' {rnd.choice(["lsr", "asr", "ror", "rol"])}.w #{rnd.randrange(1, 9)}, %d{a}')
    elif r < .72: o(f' {rnd.choice(["addi", "eori", "subi"])}.w #{rnd.randrange(16, 32000)}, %d{a}')
    elif r < .76: o(f' addq.w #{rnd.randrange(1, 9)}, {at()}(%a0)')
    elif r < .79: o(f' mulu.w #{rnd.randrange(3, 999)}, %d{a}')
    elif r < .82: o(f' swap %d{a}')
    elif r < .85: o(f' ext.l %d{a}')
    elif r < .88: o(f' move.b {at() + 1}(%a0), %d{a}')
    else:       # one or two instructions are passed over, or not
        o(rnd.choice([f' cmp.w %d{a}, %d{b}', f' tst.w {at()}(%a0)', f' btst #{rnd.randrange(16)}, %d{a}', f' cmpi.w #{rnd.randrange(0, 32000)}, %d{b}']))
        o(f' b{rnd.choice(COND) if out[-1][1:4] == "cmp" else "ne"}.s {label}f'); o(f' addq.w #{rnd.randrange(1, 9)}, %d{a}')
        if rnd.random() < .5: o(f' neg.w %d{b}')
        o(f'{label}:')
def routines(name, n, lo, hi):
    for k in range(n):
        o(' nop'); o(f'{name}_{k}:')
        for i in range(rnd.randrange(lo, hi)): line(i % 9 + 1)
        o(' rts')
o(' .section .text\n .globl work_, worlds_, rows_')
routines('w', 60, 14, 30)            # for IRQ EVERY LINE and others
for s in range(5): routines(f's{s}', 150, 12, 26)      # NEW SCENES: five sets
# UNROLLED CODE: eight routines of 600 copy instructions each
for s in range(8):
    o(f' nop\nu_{s}:'); o(' .rept 300\n move.l (%a0)+, (%a2)\n .endr'); o(' .rept 300\n move.l (%a1)+, (%a3)+\n .endr\n rts')
# their addresses. A 68000 ignores the top byte, but it keeps UltraGen64 from recompiling them before a scene is opened (HIDDEN in the Makefile)
o(' .section .rodata\n .balign 4')
o('work_:'); [o(f' .long w_{k} + 0x1000000') for k in range(60)]
o('worlds_:'); [o(f' .long s{s}_{k} + 0x1000000') for s in range(5) for k in range(150)]
o('rows_:'); [o(f' .long u_{s} + 0x1000000') for s in range(8)]
open('build/slowcode.s', 'w').write('\n'.join(out) + '\n')
