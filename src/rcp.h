// Work for the RSP and the RDP.
#ifndef RCP_H
#define RCP_H
#include "md.h"
extern u32 rcp_ticks[5];
// Asleep until an interrupt: ARM(), look whether there is anything to wait for, SLEEP(), and again. Every interrupt leaves k1
// at 0 (jit_vec_gen), so one that comes between the look and the sleep isn't missed. A branch to itself with a nop behind it
// needs no memory, and emulators that work through every instruction know it and skip to the next interrupt.
#define ARM() asm volatile("li $27, 1" ::: "memory")
#define SLEEP() asm volatile(".set push; .set noreorder; 1: bnez $27, 1b; nop; .set pop" ::: "memory")
#define SLEEP_WHILE(c) do { ARM(); if (!(c)) break; SLEEP(); } while (1)
void rcp_init(void);
void sp_done(void); void dp_done(void);     // the interrupts (irq.S)
int  rcp_running(void);             // 1 drawing, 2 FM, 4 RDP
void rcp_wait(void);                // until the RSP has nothing left to do
void rcp_wait_draw(void);           // until the last frame is drawn
void rcp_wait_rdp(void);            // and the RDP neither
void rcp_fm(s16 *stereo, int n);    // the frame's FM samples; stereo has room for n rounded up to 32, plus 32
void rcp_fm_queue(s16 *stereo, int n);  // the same, but it waits its turn; then rcp_fm_done is called
extern void (*rcp_fm_done)(void);
// what the RDP does once the drawing is over: pix through the palettes into fb (240 lines)
void rcp_picture(const frame_t *f, const u8 *pix, u16 *fb, int fbw);    // before draw_frame()
u32 rcp_colors_job(const u8 *lines, const u8 *changes);     // for draw_frame(): what rsp_colors.S gets, 0 if the RDP's commands are there already
void rcp_draw_start(const u32 *plan, const u32 *more, int with_cols);      // what rsp_plan.S gets; more: the same for a second part, or 0; with_cols: rsp_cols.S comes first
void draw_init(u32 strip_bytes);
void draw_frame(const frame_t *f, u8 *out);     // starts the RSP: 8-bit pixels as render_ref's, lines of 320
void draw_sync(void);               // before video memory is written: its copy has to be finished
#endif
