---
description: How UltraGen64 is checked against itself, against other emulators, and against a model of the real chips.
---

# Testing

An emulator can be wrong in ways that nobody notices for months. UltraGen64 is compared at three levels, each with something slower and more trustworthy.

```mermaid title="What is compared with what"
flowchart LR
  N[N64 build<br/>translators, RSP]:::rsp -->|same picture and sound,<br/>bit for bit| P[PC build<br/>interpreters, plain C]:::cpu
  P -->|same as before,<br/>5,200 pictures and<br/>13,700 of the tools| G[(Stored list)]:::mem
  P -->|900 pictures each<br/>of about 920 games| X[Genesis Plus GX]:::ext
  P -->|times and pictures| K[Nuked-MD<br/>made from chip photos]:::ext
```

These comparisons show whether pictures and sound are computed right. They don't show whether they arrive in time on an N64. For that, a robot plays games in ares while lost pictures and gaps in the sound are counted, see [results](results.md#games). Longer play, and the same in gopher64, are still to come.

## Two builds of one emulator

The same memory map, video chip and sound registers can be built for a PC. The clever parts are replaced there by simple ones: interpreters in place of the translators, `render_ref.c` in place of the drawing program, `fmref.c` in place of the FM program. The PC build is slow by comparison, easy to read, and has to give the same result.

That catches mistakes in the translators and in the RSP code. It does not catch a mistake that both builds share. For that, there are the other emulators.

| Command | What it checks | Needs |
|---|---|---|
| `tests/pc.sh` | 5,200 pictures of the test game's tour with their sound, 9,500 of its tools and 4,240 of its slowdown scenes, against stored lists | gcc, Python 3 |
| `tests/n64.sh` | the N64 build against the PC build for 100 pictures, and random stretches of 68000 code, translated against interpreted | libdragon, ares, Xvfb |
| `tests/crash.sh` | that the log of the screen after a crash says what happened and where, for 16 ways to crash; with `SHOTS=folder` it keeps the pictures to look at | the same |
| `tests/sound.sh GAME.bin` | the sound of a game against a Genesis' chips, see [below](#sound) | gcc, Python 3 with numpy, network the first time; ares and `genprof.z64` for the N64 build |
| `tests/replay.sh GAME.bin RECORDING` | that both builds play a [recording](#whole-games) to the same end; with `EMU=ultragen64.z64` that a released file does | gcc, Python 3, ares |
| `tests/no_games.sh` | that no cartridge images are in the repository | |

GitHub runs the first and the last for every pull request and builds the ROM. `tests/n64.sh` and `tests/crash.sh` are run by hand.

## Against other emulators

**Nuked-MD** simulates the Genesis from photographs of its chips. It is hundreds of times too slow to play on, but the closest thing to a real console that runs on a PC. The test game gives the same results there and here. Measured times agree within a few lines. Settled pictures are equal pixel for pixel, except at the left edge of lines where a colour changes.

**Genesis Plus GX** is fast enough for a whole library. The pictures of about 920 games were compared, 900 of each. In many games every picture is found in both. Where one isn't, it is mostly an animation that started a moment earlier, or something random.

## Whole games

A recording holds the buttons for every picture of a play from power-on, and nothing else. Packed with the game, the emulator plays it by itself:

```bash
python3 tools/pack.py ultragen64.z64 GAME.bin GAME-replay.z64 GAME.play
```

After the last button it stops and writes over the picture which version it is, how many pictures it played, how many checks were right, and `Same as recorded` or `NOT as recorded`. The checks go over the game's 64 KB of memory: 256 bytes after every picture, another piece each time, and every eight pictures the sum has to be the one that the PC build had when the play was recorded. So one photo of the screen shows that this emulator took this game from there to there, on whatever it runs. It doesn't show that the pictures looked right or came in time.

A few checks in a thousand may differ in a good play. A picture can end in the middle of a routine, and translated code doesn't stop at quite the same instruction as the interpreter. A play that has gone another way gets nearly all the later ones wrong. "Same" means at least 98 of 100, and of the last 32, which cover the whole memory once, all but two.

Recordings are made from a file with a byte per picture, up, down, left, right, B, C, A and start from bit 0 on:

```bash
python3 tools/recording.py GAME.bin BUTTONS GAME.play
REPLAY=GAME.play CHECK=1 ./host GAME.bin 0 /tmp/x     # tests/host.c, adds the checks
tests/replay.sh GAME.bin GAME.play                    # both builds
```

They name the game file by its SHA-256 and contain nothing of it. A game that keeps measured times in its memory, as GENBENCH60 does, doesn't come out the same in both builds.

## Sound

`tests/sound.sh GAME.bin 3600 out.png` plays a game with the same buttons in Genesis Plus GX and in UltraGen64 and compares what comes out, in three steps that tell a wrong sound from a different play:

1. The sound commands that the game gave in Genesis Plus GX go to Nuked-OPN2 and Nuked-PSG, which follow the sound chips clock by clock, and to our synthesis. Only the synthesis differs.
2. The whole emulator plays, in the PC build. Now the timing of the game's music program counts too.
3. The N64 build plays in ares, with the RSP, late pictures and gaps.

The recordings are lined up again every quarter of a second, because no two emulators keep the same time. Then the loudness in 26 frequency bands is compared, a hundred times a second. The waves themselves are not: a note that starts 60 microseconds later has quite another wave, and nobody hears it.

The first run found two faults that every earlier test had missed. Detuned FM voices, which make chords and leads sound wide, were detuned too little, and quiet notes of the tone generator were too loud. Both are fixed after version 0.2.6. Over 40 games, the usual difference in the FM sound fell from 0.39 to 0.16 dB, and in the tone generator's from 1.5 to 0.4 dB. In Sonic the Hedgehog the N64 build's average loudness is within 0.2 dB of the chips at every frequency.

What it leaves open: a console's own amplifier dulls the sound, more in some models than in others. UltraGen64 plays what the chips put out.

## On the console itself

GENBENCH60 brings its own tools: a self-check that compares the chips' answers with a Genesis's, a long run that keeps the first error, load sliders, a sound and sync test, and any test picture by picture. They are described in [Tools in GENBENCH60](test-tools.md). `debug.z64` adds what the N64's own chips are doing, see [Meters on the screen](meters.md).

`report.z64`, packed with the test game, needs nobody at the controller. It plays the 17 tests once, about 80 seconds, and stops at a table for a photo: the load of the processor, the RSP and the RDP in each test, lost pictures, gaps in the sound, and what the console's memory costs. That includes loads and stores that find their data in the cache, since the emulators don't agree about those, and how fast the sound chip plays at four settings.

```bash
make report.z64
python3 tools/pack.py report.z64 bench/bench.bin console-test.z64
```

## Random programs

`tests/t_jit.c` makes up 68000 instructions, runs them translated and interpreted, and compares registers, flags, memory and clocks. A new translation rule that is wrong in some corner is usually found within seconds.

## When it crashes

The emulator then shows one page that is meant to be photographed (`src/crash.c`). From top to bottom:

| On the screen | What it says |
|---|---|
| `CRASH AT 80055A04` | the address in the emulator. `FAILED AT` instead: one of its own checks failed |
| `TEST 3 FRAME 12` | the part and picture of GENBENCH60. In other games `PICTURE` and the number of pictures since the start |
| two white lines | the game's name from its header, and the emulator's version as `git describe` gives it. `-dirty` means that the files had changes that weren't committed |
| yellow | what went wrong, and the address or instruction that it went wrong with |
| green, then white | the function where it happened and those that called it, with file and line. In translated code, the 68000's or Z80's address that it was made from |
| small letters | where the 68000 and the Z80 were, line, picture, seconds since the start, and the N64 processor's registers; `va` is the address that couldn't be reached |

The program counter of the 68000 is the one from the last time that the translated code came back. In translated 68000 code the registers `s0` to `s7` are D0 to D7, and `t0` to `t7` are A0 to A7.

**L** or **R** leads on to libdragon's pages with the floating point registers and the instructions around the place. The same report goes to the debug log (ISViewer), in lines that begin with `CRASH`.

The page needs nothing that a crash may have broken. It works in an interrupt, with floating point switched off, with no memory left and with a stack pointer that is broken. It costs no time while nothing crashes, and it has no influence on where other code and variables lie: the linker puts it into a gap (`tools/order.sh`) and stops with a message when it gets too big for that. A processor that runs in circles isn't a crash, and nothing is shown for it.

`make crashtest.z64` builds an emulator that crashes on purpose, for `tests/crash.sh`.
