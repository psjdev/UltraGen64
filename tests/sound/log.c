// The PC build (tests/host.c) with a list of its sound writes (note.h). Linked in with --wrap, see tests/sound.sh.
#define NOTE_HERE
#include "note.h"
#include "../../src/md.h"
void __real_fm_write(u32, int, u32); void __wrap_fm_write(u32 t, int port, u32 v) { note(t, port, v); __real_fm_write(t, port, v); }
void __real_fm_reset(u32); void __wrap_fm_reset(u32 t) { note(t, 7, 0); __real_fm_reset(t); }
void __real_psg_write(u32, u32); void __wrap_psg_write(u32 t, u32 v) { note(t, 4, v); __real_psg_write(t, v); }
void __real_snd_frame_next(int); void __wrap_snd_frame_next(int n) {
    static int told; if (!told++ && getenv("SNDLINES")) { FILE *f = fopen(getenv("SNDLINES"), "w"); fprintf(f, "%d\n", LINES); fclose(f); }      // 262 or 313
    note(0, -1, 0); __real_snd_frame_next(n);
}
