// Runs a ROM in Genesis Plus GX (libretro) with the same arguments as host.c: the reference.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <dlfcn.h>
#include "libretro.h"
static const void *fb; static unsigned fw, fh; static size_t fp; static FILE *au; static unsigned pad, pads[8]; static int fmt;
static void vid(const void *d, unsigned w, unsigned h, size_t p) { if (d) { fb = d; fw = w; fh = h; fp = p; } }
static void as(int16_t l, int16_t r) { fwrite(&l, 2, 1, au); fwrite(&r, 2, 1, au); }
static size_t ab(const int16_t *d, size_t n) { fwrite(d, 4, n, au); return n; }
static void poll(void) {}
static int16_t inp(unsigned p, unsigned dev, unsigned i, unsigned id) {
    // our bits: 0 up 1 down 2 left 3 right 4 B 5 C 6 A 7 start
    static const int m[16] = { 4, 6, 11, 7, 0, 1, 2, 3, 5, 9, 10, 8, -1, -1, -1, -1 };     // retropad B Y sel start u d l r A X L R -> MD B A mode start .. C Y X Z
    if (p > 7 || id > 15 || m[id] < 0) return 0; return (p ? pads[p] : pad | pads[0]) >> m[id] & 1;
}
static void lg(enum retro_log_level l, const char *f, ...) {}
static bool env(unsigned c, void *d) {
    switch (c) {
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: fmt = *(int *)d; return true;
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((struct retro_log_callback *)d)->log = lg; return true;
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char **)d = "/tmp"; return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        struct retro_variable *v = d; v->value = 0;
        if (!strcmp(v->key, "genesis_plus_gx_ym2612")) v->value = getenv("FMCHIP") ? getenv("FMCHIP") : "nuked (ym2612)";
        if (!strcmp(v->key, "genesis_plus_gx_overscan")) v->value = "disabled";
        if (!strcmp(v->key, "genesis_plus_gx_region_detect")) v->value = getenv("REGION") ? getenv("REGION") : "auto";
        return v->value != 0; }
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool *)d = false; return true;
    }
    return false;
}
int main(int c, char **v) {
    void *h = dlopen(getenv("CORE"), RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
    #define S(n) __typeof__(n) *p_##n = dlsym(h, #n)
    S(retro_set_environment); S(retro_set_video_refresh); S(retro_set_audio_sample); S(retro_set_audio_sample_batch); S(retro_set_input_poll); S(retro_set_input_state); S(retro_init); S(retro_load_game); S(retro_run); S(retro_get_memory_data);
    int frames = atoi(v[2]), every = c > 4 ? atoi(v[4]) : 60; char *in = c > 5 ? v[5] : 0; char nm[300]; sprintf(nm, "%s.wav.raw", v[3]); au = fopen(nm, "wb");
    p_retro_set_environment(env); p_retro_set_video_refresh(vid); p_retro_set_audio_sample(as); p_retro_set_audio_sample_batch(ab); p_retro_set_input_poll(poll); p_retro_set_input_state(inp); p_retro_init();
    FILE *f = fopen(v[1], "rb"); static char rom[0x800000]; struct retro_game_info g = { v[1], rom, fread(rom, 1, sizeof rom, f), 0 };
    if (!p_retro_load_game(&g)) { puts("load failed"); return 1; }
    // DEV=type of port 1,type of port 2 (libretro numbers); PADS=hex,hex,...: held all the time
    if (getenv("DEV")) { void (*sd)(unsigned, unsigned) = dlsym(h, "retro_set_controller_port_device"); int a, b; if (sscanf(getenv("DEV"), "%d,%d", &a, &b) == 2) { sd(0, a); sd(1, b); } }
    if (getenv("PADS")) { char *q = getenv("PADS"); for (int i = 0; i < 8 && *q; i++) { pads[i] = strtoul(q, &q, 16); if (*q == ',') q++; } }
    unsigned char *sv = getenv("SAVE") ? p_retro_get_memory_data(0) : 0;      // SAVE=file: battery memory, read and written
    if (sv && (f = fopen(getenv("SAVE"), "rb"))) { fread(sv, 1, 65536, f); fclose(f); }
    for (int i = 0; i < frames; i++) {
        while (in && atoi(in) <= i) { pad = strtol(strchr(in, ':') + 1, 0, 16); in = strchr(in, ','); if (in) in++; }
        if (getenv("ROBOT")) {      // as in host.c
            unsigned n = i + 1, k = n & 127; pad = n < 1500 ? k < 6 ? 0x80 : k > 63 && k < 70 ? n & 128 ? 0x40 : 0x10 : 0
                : (n % 1000 < 800 ? 8 : 4) | (n % 50 < 12 ? 0x20 : 0) | (n % 24 < 6 ? 0x40 : 0) | (n % 170 < 8 ? 0x10 : 0) | (n % 600 < 5 ? 0x80 : 0);
        }
        p_retro_run();
        if (getenv("RAMLOG") && (atoi(getenv("RAMLOG")) < 2 || i == frames - 1)) { const unsigned char *m = p_retro_get_memory_data(2); printf("F %d res", i + 1); for (int k = 0, e = atoi(getenv("RAMLOG")) > 1 ? atoi(getenv("RAMLOG")) : 120; k < e; k++) printf(" %02x", m[k ^ 1]); puts(""); }
        if (getenv("LEVELS")) { static unsigned short lv[76800]; static FILE *raw; if (!raw && getenv("RAWL")) raw = fopen(getenv("RAWL"), "wb"); unsigned h = 2166136261u; for (unsigned y = 0; y < fh; y++) for (unsigned x = 0; x < fw; x++) { unsigned q = ((unsigned short *)((const char *)fb + y * fp))[x]; int r = ((q >> 11) * 255 / 31 + 17) * 2 / 69, g = ((q >> 5 & 63) * 255 / 63 + 17) * 2 / 69, b = ((q & 31) * 255 / 31 + 17) * 2 / 69; h = (h ^ (r << 6 | g << 3 | b)) * 16777619u; if (raw && x < 320 && y < 240) lv[y * 320 + x] = r << 6 | g << 3 | b; }
            printf("LH %d %08x %d %d\n", i, h, fw, fh); if (raw) fwrite(lv, 2, 76800, raw); }
        if (i % every == every - 1) {
            sprintf(nm, "%s_%05d.ppm", v[3], i + 1); FILE *o = fopen(nm, "wb"); fprintf(o, "P6 %d %d 255\n", fw, fh);
            for (unsigned y = 0; y < fh; y++) for (unsigned x = 0; x < fw; x++) {
                const char *r = (const char *)fb + y * fp; int R, G, B;
                if (fmt == RETRO_PIXEL_FORMAT_XRGB8888) { unsigned q = ((unsigned *)r)[x]; R = q >> 16 & 255; G = q >> 8 & 255; B = q & 255; }
                else { unsigned q = ((unsigned short *)r)[x]; R = (q >> 11) * 255 / 31; G = (q >> 5 & 63) * 255 / 63; B = (q & 31) * 255 / 31; }
                fputc(R, o); fputc(G, o); fputc(B, o);
            }
            fclose(o);
        }
    }
    if (sv && (f = fopen(getenv("SAVE"), "wb"))) { fwrite(sv, 1, 65536, f); fclose(f); }
    fclose(au); return 0;
}
