// Work for the RSP and the RDP.
#ifndef RCP_H
#define RCP_H
#include "md.h"
extern u32 rcp_ticks[5];
void rcp_init(void);
int  rcp_running(void);             // 1 drawing, 2 FM, 4 RDP
void rcp_wait(void);                // until the RSP has nothing left to do
void rcp_wait_draw(void);           // until the last frame is drawn
void rcp_wait_rdp(void);            // and the RDP neither
void rcp_fm(s16 *stereo, int n);    // the frame's FM samples; stereo has room for n rounded up to 32, plus 32
void rcp_fm_queue(s16 *stereo, int n);  // the same, but it waits its turn; then rcp_fm_done is called
extern void (*rcp_fm_done)(void);
void rcp_colors(void);
// what the RDP does once the drawing is over: pix through the palettes into fb (240 lines)
void rcp_picture(const frame_t *f, const u8 *pix, u16 *fb, int fbw);
void rcp_draw_start(void);
void draw_init(u32 strip_bytes);
void draw_frame(const frame_t *f, u8 *out);     // starts the RSP: 8-bit pixels as render_ref's, lines of 320
void draw_sync(void);               // before video memory is written: its copy has to be finished
extern u64 vram_dirty;
#endif
