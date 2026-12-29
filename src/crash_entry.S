# Where jit_vec_tlb (jit_entry.S) sends what isn't its own: a memory access of the emulator that goes nowhere, so a crash. libdragon's
# handler keeps the registers on the stack; if the stack pointer itself is broken that fails again, for ever, and the
# picture just stands still. So it gets another stack first, at the lower end of the 64 KB that belong to the stack.
#define k0 $26
#define k1 $27
#define sp $29
    .section .crash.entry, "ax", @progbits
    .set noreorder
    .set noat
    .globl crash_entry, crash_sp
crash_entry:
    srl k0, sp, 23
    xori k0, k0, 0x100      # 80000000 to 807FFFFF?
    andi k1, sp, 7
    or k0, k0, k1
    beqz k0, 1f
    lui k0, %hi(crash_sp)
    sw sp, %lo(crash_sp)(k0)
    lui sp, %hi(__boot_memsize)
    lw sp, %lo(__boot_memsize)(sp)
    lui k0, 0x7fff
    ori k0, k0, 0x4000
    addu sp, sp, k0         # 80000000 + memory - 48 KB
1:  la k0, inthandler
    jr k0
    nop
    .align 2
crash_sp: .word 0
