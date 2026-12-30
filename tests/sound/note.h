// Notes every sound write in the file SNDLOG: frame, master clocks into it, port << 8 | value. Port 0 to 3 is the FM chip, 4 the tone
// generator, 7 a reset of the FM chip; port -1 begins the next frame. For the PC build (log.c) and for Genesis Plus GX (tests/sound.sh).
void note(unsigned t, int port, unsigned v);
#ifdef NOTE_HERE
#include <stdio.h>
#include <stdlib.h>
void note(unsigned t, int port, unsigned v) {
    static FILE *f; static unsigned frame; if (port < 0) { frame++; return; }
    if (!f && !(f = fopen(getenv("SNDLOG") ? getenv("SNDLOG") : "/dev/null", "wb"))) exit(1);
    unsigned w[3] = { frame, t, port << 8 | (v & 255) }; fwrite(w, 4, 3, f);
}
#endif
