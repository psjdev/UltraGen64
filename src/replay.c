// Plays a recording that is packed with the game (tools/pack.py EMU GAME OUT RECORDING): buttons only, from power-on. It holds checks of
// the game's memory as well, which the PC build made when it was recorded (REPLAY in tests/host.c). At the end stands how many of them were
// right here. So one picture of the screen, from an emulator or a console, shows that this very file has played the game from there to there.
//
// Without a recording nothing of this runs. The linker leads the calls for the controller through here (--wrap in the Makefile),
// and this file lies behind the libraries, so that nothing of the emulator is in another place because of it.
#include <libdragon.h>
#include "md.h"
#include "replay.h"
#include "version.h"        // made by the Makefile
#define AT 0x10100000       // in the empty space between the emulator and the game
#define GAME_AT 0x10200000
u8 replay_on; static u32 at, n, count, check, same, late; static u16 now;      // late: one bit for each of the last 32 checks

static u32 half(u32 at) { return io_read(at & ~3) >> (at & 2 ? 0 : 16) & 0xffff; }
static void show(void) {
    char b[4][48]; int good = replay_same(same, count / REPLAY_EVERY, __builtin_popcount(late));
    snprintf(b[0], 48, "UltraGen64 %s", VERSION); snprintf(b[1], 48, "Played %lu frames", count); snprintf(b[2], 48, "%lu of %lu checks right", same, count / REPLAY_EVERY);
    snprintf(b[3], 48, good ? "Same as recorded" : "NOT as recorded"); debugf("replay: end, %s, %s, %s, %s\nDONE\n", b[0], b[1], b[2], b[3]);
    for (;;) {      // (pictures that are still waiting come first)
        surface_t s = surface_make_linear((void *)(0xA0000000 | *(volatile u32 *)0xA4400004 & 0x7fffff), FMT_RGBA16, 320, 240);
        for (int i = 0; i < 4; i++) { graphics_set_color(i < 3 ? 0xffffffff : good ? graphics_make_color(110, 240, 130, 255) : graphics_make_color(255, 90, 80, 255), graphics_make_color(0, 0, 0, 255)); graphics_draw_text(&s, 24, 24 + i * 10, b[i]); }
        wait_ms(200);
    }
}
void __real_joypad_poll(void); bool __real_joypad_is_connected(joypad_port_t p); joypad_buttons_t __real_joypad_get_buttons_held(joypad_port_t p); joypad_inputs_t __real_joypad_get_inputs(joypad_port_t p);
// The first call comes before the game starts, then one before each of its pictures.
void __wrap_joypad_poll(void) {
    __real_joypad_poll();
    if (!md.ram) { replay_on = io_read(AT) == REPLAY_MAGIC && io_read(AT + 8) == io_read(GAME_AT + 0x18c); count = io_read(AT + 4); at = io_read(AT + 12) ? 0x10000000 + io_read(AT + 12) : AT; return; }      // (what another game has left in a flash cart's memory doesn't count)
    if (!replay_on) return;
    if (n) {
        check = replay_check(check, n - 1, md.ram);
        if (n % REPLAY_EVERY == 0) { int ok = half(at + REPLAY_HEAD + count * 2 + (n / REPLAY_EVERY - 1) * 2) == REPLAY_BITS(check); same += ok; late = late << 1 | ok; if (!ok) debugf("replay: other memory at %lu\n", n); }
        if (n % 1000 == 0) debugf("replay: %lu pictures, %lu of %lu\n", n, same, n / REPLAY_EVERY);
    }
    if (n == count) show();
    now = half(at + REPLAY_HEAD + n * 2); n++;
}
bool __wrap_joypad_is_connected(joypad_port_t p) { return replay_on ? p < 2 : __real_joypad_is_connected(p); }
joypad_inputs_t __wrap_joypad_get_inputs(joypad_port_t p) { return replay_on ? (joypad_inputs_t){0} : __real_joypad_get_inputs(p); }
joypad_buttons_t __wrap_joypad_get_buttons_held(joypad_port_t p) {
    if (!replay_on) return __real_joypad_get_buttons_held(p);
    joypad_buttons_t b = {0}; u32 k = p == 0 ? now & 255 : p == 1 ? now >> 8 : 0;      // as in pads() in main.c
    b.d_up = k & 1; b.d_down = k >> 1 & 1; b.d_left = k >> 2 & 1; b.d_right = k >> 3 & 1; b.a = k >> 4 & 1; b.c_down = k >> 5 & 1; b.b = k >> 6 & 1; b.start = k >> 7 & 1; return b;
}
