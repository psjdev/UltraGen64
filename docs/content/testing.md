---
description: How UltraGen64 is tested against its own reference build, against other emulators, and against simulations of the real chips.
---

# Testing

Emulation bugs can go unnoticed for months. UltraGen64 is therefore tested in three ways, each time against something slower but more trustworthy:

```mermaid title="What each build is compared with"
flowchart LR
  N[N64 build<br/>recompilers, RSP]:::rsp -->|same video and audio,<br/>bit for bit| P[PC build<br/>interpreters, plain C]:::cpu
  P -->|same as before: 5,200<br/>frames of the tour,<br/>13,700 of the tools| G[(Stored results)]:::mem
  P -->|900 frames each<br/>of about 920 games| X[Genesis Plus GX]:::ext
  P -->|timing and frames| K[Nuked-MD<br/>based on chip photos]:::ext
```

These tests show whether the video and audio are correct, not whether they are ready in time on an N64. For speed, games are run in ares with scripted button presses while dropped frames and audio dropouts are counted; see [results](results.md#games). Longer play and the same tests in gopher64 are still to come for most games.

## N64 build and PC build

The emulator can also be built for a PC. Both builds share the memory map, the video chip and the sound registers. The complex parts are replaced by simple ones in the PC build: interpreters instead of the recompilers, `render_ref.c` instead of the drawing microcode, and `fmref.c` instead of the FM microcode. The PC build isn't optimised, but it is easy to read, and it has to produce the same output.

This catches bugs in the recompilers and the RSP code. It can't catch bugs that both builds share, which is why the output is also compared with other emulators.

| Command | What it tests | Requires |
|---|---|---|
| `tests/pc.sh` | 5,200 frames of the GENBENCH60 tour, 9,500 of its tools and 4,240 of its slowdown scenes, with sound, against stored results | gcc, Python 3 |
| `tests/n64.sh` | 100 frames in the N64 build against the PC build, and random blocks of 68000 code, recompiled against interpreted | the RDK, ares, Xvfb |
| `tests/crash.sh` | whether the crash screen's log names the right error and location, for 16 types of crash. `SHOTS=folder` saves the screenshots | the same |
| `tests/sound.sh GAME.bin` | a game's sound against the Genesis' sound chips, see [below](#sound) | gcc, Python 3 with numpy, network access the first time; ares and `genprof.z64` for the N64 build |
| `tests/replay.sh GAME.bin RECORDING` | whether both builds play an [input recording](#whole-games) to the same end. `EMU=ultragen64.z64` tests a released file | gcc, Python 3, ares |
| `tests/no_games.sh` | that the repository contains no cartridge images | |

GitHub runs the first and the last test for every pull request and builds the ROM. `tests/n64.sh` and `tests/crash.sh` are run by hand.

## Comparison with other emulators

**Nuked-MD** simulates the Genesis based on photos of its chips. It is hundreds of times too slow for playing, but it is the closest thing to a real console that runs on a PC. GENBENCH60 gives the same results in Nuked-MD and UltraGen64. The measured times agree within a few lines, and still frames match pixel for pixel, except at the left edge of lines where a colour changes.

**Genesis Plus GX** is fast enough to test a whole library. About 920 games were compared for 900 frames each. In many of them, every frame matches. Where one doesn't, the usual cause is an animation that started slightly earlier, or something random in the game.

## Whole games

An input recording stores the button presses for every frame of a playthrough, starting from power-on. When it is packed together with the game, the emulator plays it back by itself:

```bash
python3 tools/pack.py ultragen64.z64 GAME.bin GAME-replay.z64 GAME.play
```

After the last input, the game stops and the screen shows the emulator's version, the number of frames played, the number of checks passed, and either `Same as recorded` or `NOT as recorded`.

The checks cover the game's 64 KB of work RAM. After each frame, 256 bytes are added to a checksum, a different part each time. Every eight frames, that checksum has to match the one from the PC build, where the recording was made. A single photo of the final screen therefore proves that this version of the emulator played the game from start to end, on whatever hardware it ran. It doesn't prove that the frames looked right or were ready in time.

Even in a good run, a few checks in a thousand can fail. A frame can end in the middle of a routine, and recompiled code doesn't always stop at exactly the same instruction as the interpreter. Sonic 3 and Sonic & Knuckles lose 2 to 3% this way: they unpack graphics in the background and note where an interrupt stopped them. If the playthrough takes a different course, nearly all later checks fail. "Same" means that at least 96% of all checks passed, and all but two of the last 32, which cover the entire work RAM once.

Recordings are made from a file with one byte per frame. Its bits, starting with bit 0, are up, down, left, right, B, C, A and Start.

```bash
python3 tools/recording.py GAME.bin BUTTONS GAME.play
REPLAY=GAME.play CHECK=1 ./host GAME.bin 0 /tmp/x     # tests/host.c, adds the checks
tests/replay.sh GAME.bin GAME.play                    # both builds
```

`pack.py` places recordings of up to about two hours between the emulator and the game. Longer ones go after the game, which v0.2.8 and older don't support.

A recording identifies the game by its SHA-256 hash and contains no data from it. Games that store measured times in their memory, such as GENBENCH60, don't give the same result in both builds.

Eight games have been played to the end this way on a released version: Sonic the Hedgehog, Sonic the Hedgehog 2, Sonic the Hedgehog 3 (Europe), Sonic & Knuckles, Sonic 3 & Knuckles, Knuckles in Sonic 2, Dr. Robotnik's Mean Bean Machine and Sonic Spinball (Europe). The recordings and the results are in [`proofs/`](https://github.com/psjdev/UltraGen64/tree/main/proofs), with one command that repeats a run with your own copy of the game.

## Sound

`tests/sound.sh GAME.bin 3600 out.png` plays a game with the same button presses in Genesis Plus GX and in UltraGen64 and compares the sound. It does so in three steps, to tell incorrect synthesis apart from a difference in timing:

1. The sound commands from Genesis Plus GX are played by Nuked-OPN2 and Nuked-PSG, which simulate the sound chips cycle by cycle, and by UltraGen64's synthesiser. Only the synthesis can differ.
2. The whole emulator runs in the PC build. Now the timing of the game's sound driver matters too.
3. The N64 build runs in ares, which adds the RSP code, late frames and audio dropouts.

No two emulators have exactly the same timing, so the recordings are aligned again every quarter of a second. The test then compares the loudness in 26 frequency bands, a hundred times per second. It doesn't compare the waveforms themselves: a note that starts 60 microseconds later has a very different waveform, but sounds the same.

The first run found two bugs that all earlier tests had missed. Detuned FM voices, which make chords and leads sound wide, weren't detuned enough, and quiet PSG notes were too loud. Both are fixed in version 0.2.7. Over 40 games, the typical difference fell from 0.39 to 0.16 dB for FM and from 1.5 to 0.4 dB for the PSG. In Sonic the Hedgehog, the average loudness of the N64 build is within 0.2 dB of the simulated chips at every frequency.

The test doesn't cover the analogue output of a real Genesis, which muffles the sound to a different degree in each model. UltraGen64 outputs what the chips produce.

## Testing on a console

GENBENCH60 has its own tools: a self-check against the results of a Genesis, a long run that records the first error, load sliders, a sound and sync test, and frame-by-frame playback of every scene. They are described in [GENBENCH60 tools](test-tools.md). `debug.z64` also shows what the N64's chips are doing; see [Performance overlay](meters.md).

`report.z64`, packed with GENBENCH60, runs without any input. It plays the 17 scenes once, which takes about 80 seconds, and then shows a table to photograph. The table contains the CPU, RSP and RDP load of each scene, dropped frames, audio dropouts, and measurements of the console's memory speed. It also measures loads and stores that hit the cache, because emulators disagree about those, and the audio output rate at four settings.

```bash
make report.z64
python3 tools/pack.py report.z64 bench/bench.bin console-test.z64
```

## Random programs

`tests/t_jit.c` generates random 68000 instructions, runs them both recompiled and interpreted, and compares registers, flags, memory and cycle counts. If a new recompiler rule is wrong in some rare case, this usually finds it within seconds.

## When it crashes

After a crash, the emulator shows a screen that is designed to be photographed (`src/crash.c`). From top to bottom:

| On screen | Meaning |
|---|---|
| `CRASH AT 80055A04` | the address in the emulator. `FAILED AT` means that one of the emulator's own checks failed |
| `TEST 3 FRAME 12` | the scene and frame in GENBENCH60. Other games show `FRAME` and the number of frames since the start |
| two white lines | the game's name from its header, and the emulator's version from `git describe`. `-dirty` means that it was built with uncommitted changes |
| yellow | what went wrong, with the address or instruction involved |
| green, then white | the function that crashed and its callers, with file and line. For recompiled code, the original 68000 or Z80 address |
| small text | the positions of the 68000 and the Z80, line, frame, seconds since the start, and the N64 CPU's registers. `va` is the address that couldn't be accessed |

The 68000's program counter is from the last time that recompiled code returned to the emulator. In recompiled 68000 code, registers `s0` to `s7` are D0 to D7, and `t0` to `t7` are A0 to A7.

Press **L** or **R** to see the RDK's pages with the floating point registers and the instructions around the crash. The same report is also written to the debug log (ISViewer), in lines that start with `CRASH`.

The crash screen doesn't depend on anything the crash may have damaged. It runs in an interrupt, with floating point disabled, and works even without free memory or with a broken stack pointer. While nothing crashes, it costs no time. It also doesn't change where other code and variables are placed: the linker puts it into an unused gap (`tools/order.sh`) and reports an error if it no longer fits. An endless loop isn't a crash, so nothing is shown for it.

`make crashtest.z64` builds an emulator that crashes on purpose, for `tests/crash.sh`.
