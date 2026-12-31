---
sidebar_label: Introduction
description: What UltraGen64 is, which N64 chip emulates which part of a Genesis, and how far along it is.
---

# A Genesis inside a Nintendo 64

UltraGen64 is an emulator that runs Sega Genesis / Mega Drive games on a Nintendo 64. You start it from a flash cartridge like any other N64 ROM. It is written from scratch for the N64's hardware, and it is still in development.

![The test game's level: a red panda with goggles leaps between floating islands and coins](/img/game.png)

*GENBENCH60, the project's own test game, running in UltraGen64.*

A Genesis has five chips that work at the same time: two CPUs, a video chip and two sound chips. The N64 has three that can take over their work: a general-purpose CPU, a vector processor (the RSP) and a rasteriser that fills rectangles very quickly (the RDP). Most of the design comes down to deciding which of the three should do what:

```mermaid title="Which N64 chip emulates which Genesis chip"
flowchart LR
  subgraph G [Sega Genesis]
    M[68000<br/>game code]:::md
    Z[Z80<br/>sound driver]:::md
    P[PSG<br/>square waves, noise]:::md
    V[VDP<br/>video]:::md
    F[YM2612<br/>FM sound]:::md
  end
  subgraph N [Nintendo 64]
    C[VR4300<br/>CPU]:::cpu
    R[RSP<br/>vector processor]:::rsp
    D[RDP<br/>rasteriser]:::rdp
  end
  M -->|recompiled| C
  Z -->|recompiled| C
  P -->|synthesised| C
  V -->|registers and timing| C
  V -->|planes and sprites| R
  F -->|synthesised| R
  V -->|colours| D
```

Every diagram on this site uses the same colours: <span className="chip chip--cpu">blue</span> for the CPU, <span className="chip chip--rsp">red</span> for the RSP, <span className="chip chip--rdp">green</span> for the RDP, <span className="chip chip--mem">yellow</span> for data in memory, and <span className="chip chip--md">black</span> for the Genesis.

## How it works in short

**Both CPUs are recompiled.** Interpreting a single 68000 instruction takes dozens of N64 instructions, which is too slow. UltraGen64 has a dynamic recompiler that turns the game's code into N64 code, most of it before the game starts. [The 68000 recompiler](processors/m68k.md)

**Timing is exact to the clock cycle.** Every recompiled instruction still takes as many cycles as it did on the 68000, so interrupts and chip accesses happen when the game expects them. [Timing](architecture/time.md)

**Frames are drawn after the fact.** While the game runs, the emulator only records the state of the video chip for each line. The RSP then draws the whole frame while the CPU is already working on the next one. [The video chip](video/vdp.md)

**Speed doesn't come at the cost of accuracy.** All six FM channels are synthesised at the chip's original rate of 53,267 samples per second. [Sound](sound.md)

## Current state

:::caution[In development, no game is ready yet]

Version 0.2.6 is an early release. Most games boot, and many ran without a dropped frame in a short test. Demanding games still drop frames and have audio dropouts, and longer play is mostly untested.

UltraGen64 has not been tested on a real console. All speeds on this site were measured in [ares](https://ares-emu.net/), an N64 emulator for the PC. ares counts CPU and RSP cycles, including cache misses, but not the load on the RDP or the time chips spend waiting for shared memory. Expect a real console to be slower. Nobody knows yet by how much.

:::

See the [results](results.md) for measurements, [compatibility](/compatibility) for the list of games, and [known issues](known-gaps.md) for what is broken or missing.

## Where to go next

- To play a game: [Getting started](getting-started.md)
- To learn how the emulator works: [System overview](architecture/overview.md), then [One frame, start to finish](architecture/frame.md)
- To work on it: [Building](building.md) and [Testing](testing.md)
