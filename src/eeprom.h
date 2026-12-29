// Serial EEPROMs on the cartridge, for cart.c and fast.c
#pragma once
#include "md.h"
enum { NONE, EA, SEGA, ACC16, ACC32, CODE };     // how an EEPROM is wired
enum { IDLE, ADDR7, DEV, HIGH, LOW, WRITE, READ };
typedef struct { u8 bits, page; u16 mask; u8 sda, scl, out, phase, n, rw, dev; u16 at; u8 shift; } eeprom_t;
extern eeprom_t ee; extern int cart_wire;
// ---- the serial line: things happen as the clock rises (a bit is taken) and falls (the answer changes) ----
static inline __attribute__((always_inline)) void ee_line(int scl, int sda) {
    if (ee.scl && scl) {
        if (ee.sda && !sda) { ee.phase = ee.bits == 7 ? ADDR7 : DEV; ee.n = 0; ee.out = 1; }        // start
        else if (!ee.sda && sda) { ee.phase = IDLE; ee.out = 1; }                                    // stop
    } else if (!ee.scl && scl) {
        if (ee.phase == IDLE) ;
        else if (ee.n < 8) { if (ee.phase != READ) ee.shift = ee.shift << 1 | sda; ee.n++; }
        else { ee.n = 9; if (ee.phase == READ && sda) ee.phase = IDLE; }                             // the console has had enough
    } else if (ee.scl && !scl && ee.phase != IDLE) {
        u8 *m = md.sram;
        if (ee.phase == READ) {
            if (ee.n == 9) { ee.n = 0; ee.at = (ee.at + 1) & ee.mask; }
            ee.out = ee.n < 8 ? m[ee.at] >> (7 - ee.n) & 1 : 1;
        } else if (ee.n == 8) ee.out = 0;       // understood
        else if (ee.n == 9) {
            ee.n = 0; ee.out = 1; u8 b = ee.shift;
            switch (ee.phase) {
            case ADDR7: ee.at = b >> 1; ee.phase = b & 1 ? READ : WRITE; break;
            case DEV: ee.dev = b >> 1 & 7; if (b & 1) { if (ee.bits == 8) ee.at = (ee.at & 0xff) | (ee.dev << 8 & ee.mask); ee.phase = READ; } else ee.phase = ee.bits == 16 ? HIGH : LOW; break;
            case HIGH: ee.at = b << 8 & ee.mask; ee.phase = LOW; break;
            case LOW: ee.at = ee.bits == 16 ? (ee.at & 0xff00) | b : (ee.dev << 8 | b) & ee.mask; ee.phase = WRITE; break;
            case WRITE: if (m[ee.at] != b) { m[ee.at] = b; md.sram_dirty = 1; } ee.at = (ee.at & ~ee.page) | ((ee.at + 1) & ee.page); break;
            }
            if (ee.phase == READ) ee.out = m[ee.at] >> 7;
        }
    }
    ee.scl = scl; ee.sda = sda;
}
