# UltraGen64

A Genesis / Mega Drive emulator written for the Nintendo 64's own chips, and GENBENCH60, a test game that measures it.

**Not yet run on a real console.** All speeds below come from ares, a PC emulator of the N64. It counts the
processor's and the RSP's clocks, caches included, but not the graphics chip's load, nor the waiting when the chips
share memory. Expect a real console to be slower; by how much is a guess until somebody tries it.

## What's in here

| Folder | What it is |
|---|---|
| `src/`, `rsp/` | the emulator |
| `bench/` | GENBENCH60, the test game; `bench.bin` runs on any Genesis emulator and on a real Genesis; its parts are described in `bench/README.md` |
| `tests/` | the tests, see `CONTRIBUTING.md` |
| `docs/` | the documentation site: how the emulator works, with diagrams (`pnpm install && pnpm start` in there) |
| `tools/` | putting a game into the ROM, running and measuring in ares, code scheduling for the RSP |

## Your own games

    python3 tools/pack.py ultragen64.z64 GAME.bin GAME.z64

The game goes 2 MB into the file, which is also where N64FlashcartMenu loads games for outside
emulators. Plain dumps (.bin, .md, .gen) and Super Magic Drive dumps (.smd) work, up to 4 MB. Saves of games with battery memory go into the N64 cartridge's
32 KB save memory. The Expansion Pak is needed.

Controls: stick or cross pad = pad; B = A, A = B, C-down or R = C, C-left = X, C-up = Y, C-right = Z, L = Mode.
Controllers 1 and 2 work, as six-button pads.

## How it works

- The 68000 and the Z80 are translated to the N64's machine code, most of it before the game starts, the rest as it runs. Every instruction keeps its
  original clock count, and interrupts and chip accesses happen on the clock they should.
- A game that waits for the next picture does so in a loop. Such loops are found while the game runs, and the turns in which
  nothing can change are left out (`src/wait.c`): about half of the 68000's time in many games. All that happens stays the same.
- The RSP draws the picture (both planes, window, sprites, line and column scroll, shadow and highlight) and computes
  the FM sound, six channels at the original 53,267 samples a second. The RDP puts the picture together with its colours.
- Cartridges above 2 MB stay where they are; 4 KB pieces are fetched when the game reads them, so that there is memory left
  for translated code.
- Double-height pictures (Sonic 2's two player mode) go to the TV interlaced, as from a Genesis: 480 lines, every second one
  in each picture.
- Colours that change in the middle of the picture are kept as a list, so a colour change on every line costs little.
- Where graphics change while the picture is shown, it is drawn in two parts, the upper one with the old contents (`src/mid.c`).
- Code, small variables and translated code have fixed places in the caches, so that they do not push each other out. A search over recordings of about 180 games found the places of the code (`tools/places/`).
- When pictures get full, a timer looks for a second where the processor is, and the busiest translated code moves together, so that none of it pushes other parts out (`jit_pack()` in `src/jit.c`). The sound program's code is packed the same way once the game has settled.
- European games run at 50 pictures a second, on NTSC consoles too: the N64's video chip sends 313 lines then.
- The sound has one fixed rate for the whole game; what the N64's picture is longer than the Genesis' goes into the number of
  samples. While it waits, the processor stays in a loop that emulators know and skip.
- Lists that are written from end to end (colours, lines, sound) take over cache lines without reading them from memory first.

## Results (2026-12-29)

**Measured in ares, estimated for a console.** Share of the time a 60th of a second has; over 100% drops a picture.
"RSP" is drawing and FM sound together. The graphics chip (RDP) can't be measured in ares.

| Test game | Processor, average | RSP, average | Pictures dropped |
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

A real Genesis drops nothing in any part. The table counts only dropped pictures. The sound can have gaps
and clicks with none dropped, as it had up to 0.2.3, so it is checked separately now.

No game is called full speed yet. Every game gets measured again: its sound must have no gaps or clicks, a new picture must come
at every refresh, and it must not stop in a long play, in gopher64 as well as in ares.

The pictures of about 920 games were compared with Genesis Plus GX's, 900 pictures of each. In many games every picture is
found there too; where one isn't, it is mostly an animation that started a moment earlier or something random.

A game starts 1 to 3 seconds late: its code is looked for in the cartridge and translated first, so that new scenes
don't stutter.

**Correctness.** Compared with Nuked-MD, a PC emulator rebuilt from photos of Sega's chips: same measured times within a
few lines, same results of the work, and settled pictures equal pixel for pixel except the left edge of lines where a
colour changes. The N64 build and the PC build give the same picture and sound in 100 pictures of each of the 17 parts.

When interrupts, blanking, scroll, colours and registers take effect along a line was measured on Nuked-MD and is the same
here, for whole lines: a change in the middle of a line shows from the next one. That made Double Dragon 1 and 2, Killing
Game Show, Fatal Rewind, Joe and Mac and Ex-Mutants start.

## What isn't there

- written but not tested yet: games above 4 MB, saves on EEPROM chips, adapters for 3 and 4 players
- patterns rewritten at several places of one picture: all of them change at the last of these lines
- the Mega CD, 32X and the SVP chip (Virtua Racing); saves on flash chips

## Building

Needs [libdragon](https://github.com/DragonMinded/libdragon), preview branch (39d0d609 is known to work), with its place in
`N64_INST` (`/opt/libdragon` if not set):

    make ultragen64.z64
    python3 tools/pack.py ultragen64.z64 bench/bench.bin genbench60-n64.z64

`make debug.z64` builds the same with meters on the TV: how busy the three chips are, what the slowest pictures spent their time
on, pictures shown twice and gaps in the sound. Z switches them; `docs/content/meters.md` explains them.

`bench/Makefile` names what the test game needs. `tests/pc.sh` checks a change on the PC, without libdragon.

## License

GPL-3.0, see `LICENSE`. `THIRD_PARTY.md` lists what comes from others. No games are included, and none may be added.

## Attribution

UltraGen64 is written from scratch, but it stands on the work of others. Thank you to everyone behind these.

| Work | What it did for UltraGen64 |
|---|---|
| [libdragon](https://github.com/DragonMinded/libdragon) | the N64 library and toolchain that every ROM is built with |
| [Nuked-MD](https://github.com/nukeykt/Nuked-MD) and [Nuked-OPN2](https://github.com/nukeykt/Nuked-OPN2) by nukeykt | the reference for a real Genesis: when things happen, pictures and FM sound |
| [Genesis Plus GX](https://github.com/ekeeke/Genesis-Plus-GX) by Eke-Eke | the reference for the pictures and sound of whole games |
| [SingleStepTests](https://github.com/SingleStepTests): [680x0](https://github.com/SingleStepTests/680x0) and [z80](https://github.com/SingleStepTests/z80) | the test sets that both processors were checked with |
| [SGDK](https://github.com/Stephane-D/SGDK) by Stephane Dallongeville | its sample programs were the first software to run here, and tests |
| [ares](https://github.com/ares-emulator/ares) by Near and the ares team | the N64 emulator behind the tests and the measured speeds |
| [wScottSh's ares](https://github.com/wScottSh/ares) | a version of ares that also models the memory's and the graphics chip's time, used to estimate the load on a console |
| [rdp-timing-tests](https://github.com/Thar0/rdp-timing-tests) by Thar0 and [N64Research](https://github.com/Nekokabu/N64Research) by Nekokabu | times of the graphics chip measured on real consoles, which that estimate was checked against |
| [gopher64](https://github.com/gopher64/gopher64) | the second N64 emulator that UltraGen64 is tried in |
| [sodium64](https://github.com/Hydr8gon/sodium64) by Hydr8gon | an SNES emulator for the N64; keeping one sound rate for good is an idea from there |

`THIRD_PARTY.md` has the licenses of what is included.
