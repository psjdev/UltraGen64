---
description: How UltraGen64 is checked against itself, against other emulators, and against a model of the real chips.
---

# Testing

An emulator can be wrong in ways that nobody notices for months. UltraGen64 is compared at three levels, each with something slower and more trustworthy.

```mermaid title="What is compared with what"
flowchart LR
  N[N64 build<br/>translators, RSP]:::rsp -->|same picture and sound,<br/>bit for bit| P[PC build<br/>interpreters, plain C]:::cpu
  P -->|same as before,<br/>5,200 pictures| G[(Stored list)]:::mem
  P -->|900 pictures each<br/>of about 920 games| X[Genesis Plus GX]:::ext
  P -->|times and pictures| K[Nuked-MD<br/>made from chip photos]:::ext
```

These comparisons show whether pictures and sound are computed right. They don't show whether they arrive in time on an N64: crackling, an uneven pace and crashes in longer play need tests of their own, which are still to come.

## Two builds of one emulator

The same memory map, video chip and sound registers can be built for a PC. The clever parts are replaced there by simple ones: interpreters in place of the translators, `render_ref.c` in place of the drawing program, `fmref.c` in place of the FM program. The PC build is slow by comparison, easy to read, and has to give the same result.

That catches mistakes in the translators and in the RSP code. It does not catch a mistake that both builds share. For that, there are the other emulators.

| Command | What it checks | Needs |
|---|---|---|
| `tests/pc.sh` | 5,200 pictures of the test game with their sound, against a stored list | gcc |
| `tests/n64.sh` | the N64 build against the PC build for 100 pictures, and random stretches of 68000 code, translated against interpreted | libdragon, ares, Xvfb |
| `tests/no_games.sh` | that no cartridge images are in the repository | |

GitHub runs the first and the third for every pull request and builds the ROM. `tests/n64.sh` is run by hand.

## Against other emulators

**Nuked-MD** simulates the Genesis from photographs of its chips. It is hundreds of times too slow to play on, but the closest thing to a real console that runs on a PC. The test game gives the same results there and here. Measured times agree within a few lines. Settled pictures are equal pixel for pixel, except at the left edge of lines where a colour changes.

**Genesis Plus GX** is fast enough for a whole library. The pictures of about 920 games were compared, 900 of each. In many games every picture is found in both. Where one isn't, it is mostly an animation that started a moment earlier, or something random.

## Random programs

`tests/t_jit.c` makes up 68000 instructions, runs them translated and interpreted, and compares registers, flags, memory and clocks. A new translation rule that is wrong in some corner is usually found within seconds.
