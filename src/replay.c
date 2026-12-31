// Plays a recording that is packed with the game (tools/pack.py EMU GAME OUT RECORDING): buttons only, from power-on, two bytes
// for every picture of the game. At its end stands a check of the game's memory through all of these pictures, and whether it is
// the one that the PC build had when it was recorded (REPLAY in tests/host.c). So one picture of the screen, from an emulator or a
// console, shows that this very file has played the game from there to there.
//
// Without a recording nothing of this runs. The linker leads the calls for the controller through here (--wrap in the Makefile),
// and this file lies behind the libraries, so that nothing of the emulator is in another place because of it.
#include <libdragon.h>
#include "m68k.h"
#include "md.h"
#include "replay.h"
#include "version.h"        // made by the Makefile
#define AT 0x10100000       // in the empty space between the emulator and the game
#define GAME_AT 0x10200000
static u8 on; static u32 n, count, check = REPLAY_FIRST; static u16 now;

static void show(void) {
    char b[4][48]; u32 want = io_read(AT + 16);
    snprintf(b[0], 48, "UltraGen64 %s", VERSION); snprintf(b[1], 48, "Played %lu pictures", count); snprintf(b[2], 48, "Check %08lX", check);
    snprintf(b[3], 48, want == check ? "Same as recorded" : "NOT as recorded: %08lX", want); debugf("replay: end, %s, %s, %s, %s\nDONE\n", b[0], b[1], b[2], b[3]);
    for (;;) {     // (pictures that are still waiting come first)
        surface_t s = surface_make_linear((void *)(0xA0000000 | *(volatile u32 *)0xA4400004 & 0x7fffff), FMT_RGBA16, 320, 240);
        for (int i = 0; i < 4; i++) { graphics_set_color(i < 3 ? 0xffffffff : want == check ? graphics_make_color(110, 240, 130, 255) : graphics_make_color(255, 90, 80, 255), graphics_make_color(0, 0, 0, 255)); graphics_draw_text(&s, 24, 24 + i * 10, b[i]); }
        wait_ms(200);
    }
}
void __real_joypad_poll(void); bool __real_joypad_is_connected(joypad_port_t p); joypad_buttons_t __real_joypad_get_buttons_held(joypad_port_t p); joypad_inputs_t __real_joypad_get_inputs(joypad_port_t p);
// The first call comes before the game starts, then one before each of its pictures.
void __wrap_joypad_poll(void) {
    __real_joypad_poll();
    if (!md.ram) { on = io_read(AT) == REPLAY_MAGIC && io_read(AT + 8) == io_read(GAME_AT + 0x18c); count = io_read(AT + 4); return; }      // (what another game has left in a flash cart's memory doesn't count)
    if (!on) return;
    if (n) { check = replay_check(check, n - 1, md.ram, cpu68k.r[15], md.rom_size); if (n % 1000 == 0 || n == count) debugf("replay: %lu %08lx\n", n, check); }
    if (n == count) show();
    now = io_read(AT + REPLAY_HEAD + (n & ~1) * 2) >> (n & 1 ? 0 : 16); n++;
}
bool __wrap_joypad_is_connected(joypad_port_t p) { return on ? p < 2 : __real_joypad_is_connected(p); }
joypad_inputs_t __wrap_joypad_get_inputs(joypad_port_t p) { return on ? (joypad_inputs_t){0} : __real_joypad_get_inputs(p); }
joypad_buttons_t __wrap_joypad_get_buttons_held(joypad_port_t p) {
    if (!on) return __real_joypad_get_buttons_held(p);
    joypad_buttons_t b = {0}; u32 k = p == 0 ? now & 255 : p == 1 ? now >> 8 : 0;      // as in pads() in main.c
    b.d_up = k & 1; b.d_down = k >> 1 & 1; b.d_left = k >> 2 & 1; b.d_right = k >> 3 & 1; b.a = k >> 4 & 1; b.c_down = k >> 5 & 1; b.b = k >> 6 & 1; b.start = k >> 7 & 1; return b;
}
