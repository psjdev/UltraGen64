/* Marks for tools/rspopt.py: a stretch of straight code between OPT_BEGIN and OPT_END is put in
   the best order it finds. The pools are the registers whose contents don't matter outside. */
#ifdef PLAIN
.macro OPT_BEGIN name, vpool=0, spool=0
    .globl __opt_\name\()_vpool, __opt_\name\()_spool
    .equ __opt_\name\()_vpool, \vpool
    .equ __opt_\name\()_spool, \spool
    .globl __opt_\name\()_begin
__opt_\name\()_begin:
.endm
.macro OPT_END name
    .globl __opt_\name\()_end
__opt_\name\()_end:
.endm
#endif
