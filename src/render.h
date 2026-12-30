#ifndef RENDER_H
#define RENDER_H
#include "md.h"
// One byte per pixel: colour 0-63 (0 is the backdrop), +64 in shadow, +128 highlighted.
u32 frame_colours(const frame_t *f);
void frame_palettes(const frame_t *f, u16 (*out)[64]);      // all of them written out
void render_ref(const frame_t *f, u8 *out, int stride);
int render_mid(const frame_t *f, u8 *out, int stride);
#endif
