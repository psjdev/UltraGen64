# UltraGen64

UltraGen64 is a Sega Genesis / Mega Drive emulator for the Nintendo 64, written from scratch for the console's own hardware. This
repository also contains GENBENCH60, a Genesis benchmark game used to measure it.

**It has not been tested on a real console yet.** All speeds below come from ares, an N64 emulator for the PC. ares counts CPU and RSP
cycles, including cache misses, but not the load on the graphics chip (RDP) or the time chips spend waiting for shared memory. Expect a
real console to be slower. How much slower is unknown.

The [documentation site](https://psjdev.github.io/UltraGen64/) explains how the emulator works and lists how well each game runs.
[`proofs/`](proofs/) holds recordings that play whole games by themselves, to check that a release can finish them.

## Playing a game

    python3 tools/pack.py ultragen64.z64 GAME.bin GAME.z64

This combines the emulator with your own dump of a game. Plain dumps (.bin, .md, .gen) and Super Magic Drive dumps (.smd) of up to 5 MB
work. The game is placed 2 MB into the file, which is also where N64FlashcartMenu loads games for external emulators. The Expansion Pak
is required. Battery-backed saves go into the N64 cartridge's 32 KB of save memory.

| Genesis | N64 |
|---|---|
| D-pad | analog stick or D-pad |
| A, B, C | B, A, C-down or R |
| X, Y, Z | C-left, C-up, C-right |
| Start, Mode | Start, L |

Controllers 1 and 2 work and act as six-button controllers.

## How it works

**CPUs**
- The 68000 and the Z80 are dynamically recompiled to N64 machine code. Most of the code is recompiled before the game starts, the rest
  while it runs. Every instruction keeps its original cycle count, and interrupts and chip accesses happen on the right cycle.
- Idle loops, in which a game only waits for the next frame, are detected at run time and skipped (`src/wait.c`). In many games this
  saves about half of the 68000's time. The result is the same as if the loop had run.
- The Z80 spends more than half of its time waiting for the next note or for the sound chip. Two rounds that begin in the same state and
  write nothing show that it waits, and the rest of the wait is skipped (`z_back` in `src/z80_entry.S`).
- Cartridges larger than 2 MB are not loaded into memory. They are read in 4 KB pages as the game needs them, which leaves room for
  recompiled code.

**Video**
- The RSP draws both planes, the window and the sprites, including line and column scrolling and shadow/highlight. The RDP then applies
  the colours.
- Colour changes during a frame are kept as a list, so changing a colour on every line costs little.
- If a game changes graphics while they are being displayed, the frame is drawn in two parts, the upper one with the old graphics
  (`src/mid.c`).
- Interlaced double-resolution modes, such as the two-player mode of Sonic 2, are output as 480 interlaced lines, as on a Genesis.
- European games run at 50 frames per second, also on NTSC consoles. The N64's video chip is switched to 313 lines for them.

**Sound**
- The RSP synthesises all six FM channels at the original rate of 53,267 samples per second.
- The playback rate never changes. N64 frames are slightly longer than Genesis frames, so each one gets slightly more samples.

**Speed**
- Much of the speed depends on the CPU's small caches. The emulator's functions, its most used variables and the recompiled code have
  fixed cache locations, so that they don't evict each other. The function layout was found by a search over recordings of 151 game
  scenes (`tools/places/`).
- When frames start to take too long, the emulator samples what the CPU is doing for about half a second and moves the busiest recompiled
  code together, so that it doesn't conflict in the cache (`jit_pack()` in `src/jit.c`). The Z80's code is packed the same way once the
  game has settled.
- Buffers that are written from start to end (colours, line data, audio) claim their cache lines without first reading them from memory.
- While the CPU waits, it runs an idle loop that N64 emulators recognise and skip.

## Results (2026-12-29)

These are the 17 scenes of GENBENCH60, **measured in ares**. The percentages show how much of a frame's time (1/60 of a second) the chip
needs on average. Above 100%, frames are dropped. The RSP figure covers drawing and FM sound. The RDP can't be measured in ares.

| Scene | CPU | RSP | Dropped frames |
|---|---|---|---|
| 1 processor | 29% | 37% | 0 of 132 |
| 2 copying | 46% | 37% | 0 of 245 |
| 3 80 sprites | 32% | 72% | 0 of 246 |
| 4 line scroll | 30% | 34% | 0 of 245 |
| 5 column scroll | 33% | 49% | 0 of 243 |
| 6 line interrupts, one on every line | 68% | 34% | 0 of 251 |
| 7 shadow and light | 28% | 69% | 0 of 243 |
| 8 game | 37% | 39% | 0 of 120 |
| 9 all at once | 52% | 84% | 0 of 245 |
| 10 3D road | 84% | 42% | 0 of 242 |
| 11 3D hall | 72% | 40% | 0 of 243 |
| 12 tilting | 44% | 73% | 0 of 243 |
| 13 fire and arms | 48% | 51% | 0 of 243 |
| 14 searchlight | 72% | 45% | 0 of 244 |
| 15 chase | 83% | 45% | 0 of 260 |
| 16 rotation | 50% | 53% | 0 of 244 |
| 17 more colours | 29% | 82% | 0 of 243 |

A real Genesis drops no frames in any scene. The table doesn't show audio dropouts, which are checked separately: up to version 0.2.3,
the sound could crackle or cut out even when no frames were dropped.

**Games.** No game is called full speed yet. For that, a game has to show a new frame at every screen refresh, without audio dropouts,
clicks or freezes over long play, in gopher64 as well as in ares. All games are still being tested against this.

Games start with a delay of half a second to a second. The emulator uses that time to find and recompile the game's code, which avoids
stutter in new scenes.

**Accuracy.** About 920 games were compared with Genesis Plus GX for 900 frames each. In many of them every frame matches. Where one
doesn't, the usual cause is an animation that started slightly earlier, or something random in the game.

GENBENCH60 was also compared with Nuked-MD, a PC emulator based on photos of Sega's chips. The results are identical, the measured times
agree within a few lines, and still frames match pixel for pixel, except at the left edge of lines where a colour changes. The N64 build and
the PC build produce the same video and audio in 100 frames of each of the 17 scenes.

Nuked-MD was also used to measure when interrupts, blanking, scrolling, colours and registers take effect within a line. UltraGen64
follows these timings for whole lines, so a change in the middle of a line shows from the next one on. Getting this right made Double
Dragon 1 and 2, Killing Game Show, Fatal Rewind, Joe and Mac and Ex-Mutants start.

## Not supported yet

- Tiles that are rewritten at several points during one frame: all of them change at the last of these lines
- Virtua Racing at full speed. The extra processor in its cartridge, the SVP, is recompiled too, but busy races reach about two thirds of
  full speed
- Saves on flash chips
- The Mega CD and the 32X

## Repository layout

| Folder | Contents |
|---|---|
| `src/`, `rsp/` | the emulator |
| `bench/` | GENBENCH60. `bench.bin` runs in any Genesis emulator and on a real Genesis; see `bench/README.md` |
| `tests/` | the tests; see `CONTRIBUTING.md` |
| `docs/` | the documentation site. Run `pnpm install && pnpm start` in there to view it locally |
| `tools/` | scripts for adding a game to the ROM, running and profiling in ares, and scheduling RSP code. `tools/live/` is a page that runs the emulator in a browser and shows its recompiled code and caches |

## Building

You need the [Reality Development Kit](https://github.com/n64brew/realitydevkit) (RDK, the new name of libdragon). Commit
1b4bb921 is known to work. `N64_INST` has to point to it, unless it is in `/opt/rdk`.

    make ultragen64.z64
    python3 tools/pack.py ultragen64.z64 bench/bench.bin genbench60-n64.z64

`make debug.z64` builds a version with a performance overlay. It shows the load on all three chips, what the slowest frames spent their
time on, repeated frames and audio dropouts. Press Z to switch between its pages; `docs/content/meters.md` explains them.

`bench/Makefile` lists what is needed to build the benchmark. `tests/pc.sh` tests a change on the PC and doesn't need the RDK.

## License

GPL-3.0, see `LICENSE`. Code and data from other projects are listed in `THIRD_PARTY.md`. This repository contains no games, and none may
be added.

## Credits

UltraGen64 is written from scratch, but it wouldn't exist without the work of others. Thank you to everyone behind these projects:

| Project | How UltraGen64 uses it |
|---|---|
| [Reality Development Kit](https://github.com/n64brew/realitydevkit), formerly libdragon | the N64 library and toolchain used to build every ROM |
| [Nuked-MD](https://github.com/nukeykt/Nuked-MD) and [Nuked-OPN2](https://github.com/nukeykt/Nuked-OPN2) by nukeykt | the reference for a real Genesis: timing, video and FM sound |
| [Genesis Plus GX](https://github.com/ekeeke/Genesis-Plus-GX) by Eke-Eke | the reference for the video and audio of whole games |
| [SingleStepTests](https://github.com/SingleStepTests): [680x0](https://github.com/SingleStepTests/680x0) and [z80](https://github.com/SingleStepTests/z80) | the test suites used to check both CPUs |
| [SGDK](https://github.com/Stephane-D/SGDK) by Stephane Dallongeville | its sample programs were the first software to run here, and still serve as tests |
| [ares](https://github.com/ares-emulator/ares) by Near and the ares team | the N64 emulator used for the tests and speed measurements |
| [wScottSh's ares](https://github.com/wScottSh/ares) | a version of ares that also models memory and RDP timing, used to estimate the load on a real console |
| [rdp-timing-tests](https://github.com/Thar0/rdp-timing-tests) by Thar0 and [N64Research](https://github.com/Nekokabu/N64Research) by Nekokabu | RDP timings measured on real consoles, used to check that estimate |
| [gopher64](https://github.com/gopher64/gopher64) | the second N64 emulator used for testing |
| [sodium64](https://github.com/Hydr8gon/sodium64) by Hydr8gon | an SNES emulator for the N64, which gave us the idea of never changing the audio rate |

`THIRD_PARTY.md` has the licenses of everything that is included.
