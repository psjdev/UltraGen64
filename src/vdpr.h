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
#define VP_VRAM   0xE80     /* the console's video memory, and the copy that is drawn from */
#define VP_COPY   0xE84
#define VP_DIRTY  0xE88     /* 64 bits, one per KB that changed */
#define VP_STRIPS 0xE90     /* list and count */
#define VP_NSTRIP 0xE94
#define VP_CLEAN  0xE98     /* how far a KB that didn't change is passed over in the video memory: 1024, or 0 if it has only the others */
                            /* 0xE9C: 4 bytes unused */
#define VP_SMASK  0xEA0     /* which strips of 8 lines have sprites, bit 0 on top */
#define VP_SLAYER 0xEA4     /* where sprites are drawn to: lines of 336 */
#define VP_SEGS   0xEA8
#define VP_NSEG   0xEAC
#define VP_OUT    0xEB0     /* lines of 320 */
#define VP_WIDTH  0xEB4     /* 320 or 256 */
#define VP_MAXSPR 0xEB8     /* sprites a line */
#define VP_NTS    0xEBC     /* what the rows of the name tables are counted from */
#define VP_ATTR   0xEC0     /* 8 x 2 halfwords by the top bits of a name table word */
#define VP_ATTRS  0xEE0     /* the same for sprites */
#define VP_GROUPS 0xF00     /* 20 x first line, line after the last, a word of VP_LISTS: from where to where sprites hold */
#define VP_LISTS  0xF04     /* 15 x sprites of 16 lines, every 8 bytes: where they are, and how many in the upper 8 bits */
#define VPARAMS   0x120
#ifndef __ASSEMBLER__
#include "m68k.h"
typedef struct { u32 dst; u16 nt, mask, first; u8 again, count; u16 skip, len; } vstrip_t;    // first and mask in bytes; len: bytes a line; again: written a second time so many * 8 bytes further on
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
