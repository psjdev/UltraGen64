// What the RSP's drawing code (rsp_vdp.S) gets from the CPU (draw.c).
#ifndef VDPR_H
#define VDPR_H
#define ROWS    0x000       /* 8 lines of 336 pixels: a strip of a plane, or sprites */
#define ROWLEN  336
#define NTBUF   0xA80       /* a row of a name table (256), or the sprite list (640) */
#define CELLS   0xD00       /* 2 patterns of 32 bytes */
#define TMPZ    0xD40       /* a decoded pattern (64) with as much emptiness before and after it */
#define LISTB   0xE00       /* 8 entries of a list */
#define VDATA   0xE80       /* constants from here on */
/* parameters at the start of VDATA, 32-bit words */
#define VP_VDP    0xE80     /* rsp_vdp.S, and rsp_sprites.S, which comes before it if there are sprites */
#define VP_COPY   0xE84     /* the copy of the video memory that is drawn from */
#define VP_SPRITES 0xE88
#define VP_GATHER 0xE8C     /* what rsp_gather.S gets (G_), which runs between the rows and the lines, or 0 */
#define VP_STRIPS 0xE90     /* list and count */
#define VP_NSTRIP 0xE94
#define VP_GCODE  0xE98     /* that program */
#define VP_PART   0xF7C     /* (behind the last list) strips with this bit in `mask` are not for this part of the picture: STRIP_LOWER, STRIP_UPPER, or 0 */
#define VP_COLORS 0xE9C     /* what rsp_colors.S gets that comes next, 0 if nothing does */
#define VP_SMASK  0xEA0     /* which strips of 8 lines have sprites, bit 0 on top */
#define VP_SLAYER 0xEA4     /* where sprites are drawn to: lines of SPITCH, from 8 pixels left of the picture on */
#define SPITCH    384       /* (room for a sprite left and right of them, and for 8 lines above and below) */
#define VP_SEGS   0xEA8
#define VP_NSEG   0xEAC
#define VP_OUT    0xEB0     /* lines of 320 */
#define VP_WIDTH  0xEB4     /* 320 or 256 */
#define VP_MAXSPR 0xEB8     /* sprites a line */
#define VP_NTS    0xEBC     /* what the rows of the name tables are counted from */
#define VP_ATTR   0xEC0     /* 8 x 2 halfwords by the top bits of a name table word: the attributes / 16, and what every pixel gets */
#define VP_ATTRS  0xEE0     /* the same for sprites */
#define VP_GROUPS 0xF00     /* 20 x first line, line after the last, a word of VP_LISTS: from where to where sprites hold */
#define VP_SOON   0xF02     /* rsp_sprites.S leaves there instead, for each 8 lines, which 32 pixels it has drawn to: 30 halfwords, bit 0 on the left */
#define VP_LISTS  0xF04     /* 15 x sprites of 16 lines, every 8 bytes: where they are, and how many in the upper 8 bits */
#define VPARAMS   0x120
#define STRIP_LOWER 0x8000
#define STRIP_UPPER 0x4000
// The same for rsp_plan.S, which runs before it. Its memory:
#define PL_NT     0x000     /* the rows of the name tables that are kept unpacked, 128: address in the video memory and size, 0xffff if none */
#define PL_USES   0x100     /* which KBs their patterns lie in, a bit for two of them */
#define PL_GOOD   0x300     /* which fours of cells are as the video memory says */
#define PL_NEED   0x500     /* which this picture shows */
#define PL_BITS   0x700     /* a bit for each 32 bytes of video memory: they changed */
#define PL_NTB    0x900     /* one row */
#define PL_LINEB  0x800     /* 2 x 8 lines (line_t) (this and the next: at a multiple of 512) */
#define PL_OUTB   0xA00     /* 2 x 8 entries of the list that is being written */
#define PL_LAST   0xB00     /* a byte for each row: the last picture showed it */
#define PL_TURN   0xB80     /* the row that was made last */
#define PL_NCOLS  0xB84     /* P_NCOLS and P_MOST of the last picture */
#define PL_MOST   0xB88
#define PL_KEPT   0x680     /* what changed, while rsp_cols.S runs (that leaves this and PL_BITS alone) */
#define PL_BUFA   0x000     /* 1 KB each, before the rows are here */
#define PL_BUFB   0x800
#define PL_ROWS   0x500     /* bytes that are kept of these from picture to picture, and PL_LAST with PL_TURN */
#define PL_ROWS2  0x090
#define PDATA     0xD00
#define P_LINES   0xD00     /* frame_t's lines, 0 if the copy is there already, and that copy */
#define P_LCOPY   0xD04
#define P_VRAM    0xD08
#define P_COPY    0xD0C
#define P_DIRTY   0xD10     /* 64 bits, one for each KB to be brought up to date */
#define P_MARK    0xD18     /* the same for those that count as all new */
#define P_CLEAN   0xD20     /* how far a KB is passed over in P_VRAM, 1024 or 0 */
#define P_WHAT    0xD24     /* PLAN_* */
#define P_ROWS    0xD28     /* where the rows' lists are kept, PL_ROWS + PL_ROWS2 bytes */
#define P_ARENA   0xD2C     /* the rows themselves */
#define P_FROM    0xD30     /* lines */
#define P_TO      0xD34
#define P_W       0xD38
#define P_SLAYER  0xD3C
#define P_SMASK   0xD40     /* strips of 8 lines with sprites, and with some that change the light */
#define P_OPS     0xD44
#define P_SEGS    0xD48
#define P_STRIPS  0xD4C
#define P_VDATA   0xD50     /* the drawing program: data from VDATA on, its parameters */
#define P_VPARAMS 0xD54
#define P_MOST    0xD5C     /* rows there is room for */
#define P_SETS    0xD60     /* 8 planes_t */
#define P_CHANGES 0xDC0     /* frame_t's colour changes, their copy, and how many pieces of 960 bytes */
#define P_CCOPY   0xDC4
#define P_NCOPY   0xDC8
#define P_NCOLS   0xDCC     /* strips that rsp_cols.S has put at the front of the list; -1: as many as in the part of the picture before this one */
/* and for rsp_cols.S, which gets the same: */
#define P_COLS    0xDD0     /* frame_t's column scrolls */
#define P_STRIPEND 0xDD4    /* the last 8 strips there is room for */
#define P_LAYEND  0xDD8     /* the layer ends here; P_MOST is made less by what it takes */
#define P_HEIGHT  0xDDC
#define P_PCODE   0xDE0     /* rsp_plan.S */
#define P_GATHER  0xDE4     /* as VP_GATHER */
#define P_CCODE   0xD58     /* rsp_cols.S */
#define P_HCOPY   0xDE8     /* the copy of P_COLS, and how many pieces of 960 bytes */
#define P_NHCOPY  0xDEC
#define PPARAMS   0xF0
#define LINE_AT_A 32        /* flag of a line in the copy: hs_a and vs_a are the upper and the lower half of where its first pixel lies */
#define LINE_AT_B 128
/* the memory of rsp_sprites.S */
#define SP_RECT   0x000     /* 8 lines of 40 pixels, twice */
#define SP_PATS   0x940     /* a sprite's patterns, up to 16 */
#define SP_RECT2  0x200
#define SP_CNT    0x340     /* sprites that each line has had, cells of them, and if it had any; 8 more before and behind */
#define SP_DOTS   0x440
#define SP_SEEN   0x540
#define SP_LIST   0x640     /* up to 80 sprites */
#define SP_WAYS   0x8D0
#define SP_SAVE   0x8E0
#define SP_FIRST  0x8E4
#define SP_LAST   0x8E8
#define SP_NEXT   0x8EC
#define SP_SOON   0x902     /* VP_SOON in the making, one more before and behind */
#define VK1       0xFA0     /* constants of rsp_vdp.S */
// For rsp_gather.S, in RDRAM: numbers from draw.c, then copies of the lines and of their columns' heights, which rsp_cols.S makes
#define G_ROWS    0x00      /* P_ROWS, P_ARENA */
#define G_ARENA   0x04
#define G_LAYER   0x08      /* where plane A's line 0 goes, 352 bytes each; plane B's come LAYER_B behind them */
#define G_HEIGHT  0x0C
#define G_NTS     0x10      /* the name tables, 2 halfwords */
#define G_SHIFT   0x14      /* their planes_t's wsh, hmask, */
#define G_DOWN    0x18
#define G_ACROSS  0x1C      /* pixels across - 1 */
#define G_NCOLS   0x20
#define G_LINES   0x40
#define G_COLS    0xF40
#define LAYER_B   (240*352)
/* its memory */
#define GA_NT     0x000     /* as PL_NT */
#define GA_HEAD   0x100
#define GA_ROWS   0x140     /* where the 32 rows of each plane lie */
#define GA_LINES  0x400     /* (at a multiple of 128) */
#define GA_COLS   0x480
#define GA_HIGH   0x280     /* the heights of 21 columns, and 128 bytes on those of plane B */
#define GA_ROW    0x380     /* where GA_ROWS has their rows, and how far down in them the line is, in bytes */
#define GA_SUB    0x3C0
#define GA_PIECES 0x500     /* 2 x 21 pieces of 16 pixels, of two lines each, as they come */
#define GA_PIECES2 0x7A0
#define GA_LINE   0xA40     /* two lines */
/* the memory of rsp_cols.S */
#define CL_LINES  0x000     /* 8 lines */
#define CL_COLS   0x080     /* the heights of the columns, of both planes (80 bytes) */
#define CL_NEW    0x100     /* those of one plane, 21 */
#define CL_HAVE   0x140     /* those of the layer in work, */
#define CL_FROM   0x180     /* the last line that each column has that height on, */
#define CL_HAVE2  0x340     /* and the same for the other one */
#define CL_OTHER  0x3C0     /* and its registers */
#define CL_BUF    0x400     /* 640 bytes; before that G_ */
#define CL_SAVE   0x1C0
#define CL_RA     0x1D4
#define CL_OUT    0x200     /* 2 x 8 strips (at a multiple of 512) */
#define PLAN_LISTS 1        /* make the lists; else draw.c has */
#define PLAN_DROP  2        /* no row is good any more */
#define PLAN_COLS  8        /* lines that scroll by columns: rsp_cols.S runs once the memory is copied, and then this program again (PLAN_COPIED) */
#define PLAN_COPIED 16
#define PLAN_WIDE  4        /* rows have room for 128 cells */
// And for rsp_colors.S, which comes last. Its memory:
#define PC_CODE    0x000    /* that program */
#define PC_LINES   0x004    /* the copies of the lines and of the colour changes, and how many changes */
#define PC_CHANGES 0x008
#define PC_N       0x00C
#define PC_HEIGHT  0x010
#define PC_WIDE    0x014    /* (width - 1) * 4 */
#define PC_Y0      0x018    /* lines of the border above */
#define PC_SHADES  0x01C    /* 3 with shadow and highlight, or 1 */
#define PC_LIST    0x020    /* where the commands go (at a multiple of 8), and the palettes */
#define PC_TLUT    0x024
#define PC_END     0x028    /* where the address of the commands' end goes: 8 bytes */
#define PC_PIX     0x02C    /* the colour numbers */
#define PC_HEAD    0x030    /* the first 5 commands */
#define PC_TOP     0x058    /* the upper border's colour */
#define PC_PAL0    0x060    /* the first palette */
#define PC_K       0x0E0    /* constants */
#define PCOLORS    0x110
#define PC_CRAM    0x180    /* the palette now, 9 bits a colour, and the same as it is shown */
#define PC_SHOWN   0x200
#define PC_RGB     0x280    /* 3 x 64 colours for the RDP */
#define PC_CHB     0x400    /* 2 x 64 changes (at a multiple of 512) */
#define PC_TAB     0x500    /* palette << 8 | backdrop of each line */
#define PC_CMD     0x800    /* 2 x 32 commands (at a multiple of 1024) */
#define PC_LINEB   0xA00
#ifndef __ASSEMBLER__
#include "m68k.h"
// (rsp_cols.S puts STRIP_LOWER or STRIP_UPPER into mask: seen only below P_TO, or only above it)
typedef struct { u32 dst; u16 nt, mask; u8 from, first; u8 again, count; u16 skip, len; } vstrip_t;    // first and mask in bytes; len: bytes a line; again: written a second time so many * 8 bytes further on. Not all of its lines: from where on / 16 bytes, and how many fewer in dst's upper 8 bits
typedef struct { u32 a, b; u16 x; u8 flags, line; u32 spr; } vseg_t;            // from x on, to the right edge or the next segment; spr: the sprites' line
typedef struct { s16 y, x; u16 attr; u8 w, h; } vspr_t;      // w: cells, + 8 x the number of its range of lines from 1, or 0 if it holds in all; h: lines
#endif
#define SEG_OFF  1
#define SEG_SPR  2
#define SEG_SH   4
#define SEG_LEFT 8
#define SEG_LAST 16
#define SEG_OPS  32     /* there may be sprites that change the light */
#define SEG_ANY 64      /* always set */
#endif
