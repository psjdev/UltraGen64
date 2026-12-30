---
sidebar_label: Introduction
description: What UltraGen64 is, how it divides a Genesis among the Nintendo 64's chips, and where it stands.
---

# A Genesis inside a Nintendo 64

UltraGen64 is an emulator in development that runs Sega Genesis / Mega Drive games on a Nintendo 64. It is a program of its own that a flash cartridge can start, and it was written for the N64's own chips from the first line.

![The test game's level: a red panda with goggles leaps between floating islands and coins](/img/game.png)

*A picture of GENBENCH60, the project's own test game, as the emulator draws it.*

A Genesis has five parts that work at the same time: two processors, a video chip and two sound generators. An N64 has three to offer: a general processor, a vector processor for the drawing and the sound, and a chip that fills rectangles very fast. Nearly every design decision in UltraGen64 follows from giving each of the five to the one of the three that suits its work.

```mermaid title="Which N64 chip does the work of which Genesis chip"
flowchart LR
  subgraph G [Sega Genesis]
    M[68000<br/>the game's program]:::md
    Z[Z80<br/>the sound program]:::md
    P[PSG<br/>tone generator]:::md
    V[VDP<br/>picture]:::md
    F[YM2612<br/>FM sound]:::md
  end
  subgraph N [Nintendo 64]
    C[VR4300<br/>main processor]:::cpu
    R[RSP<br/>vector processor]:::rsp
    D[RDP<br/>pixel filler]:::rdp
  end
  M -->|translated| C
  Z -->|translated| C
  P -->|added up| C
  V -->|noted| C
  V -->|drawn| R
  F -->|computed| R
  V -->|coloured| D
```

In every diagram on this site <span className="chip chip--cpu">blue</span> is the main processor, <span className="chip chip--rsp">red</span> the RSP, <span className="chip chip--rdp">green</span> the RDP, <span className="chip chip--mem">yellow</span> something kept in memory, and <span className="chip chip--md">black</span> the Genesis itself.

## The ideas behind it

**Translate the programs.** Interpreting one 68000 instruction takes dozens of N64 instructions. UltraGen64 rewrites the game's code as N64 code instead, mostly before the game starts. [How the translator works](processors/m68k.md)

**Count every clock.** Each translated instruction still costs what it cost on the 68000, so interrupts and chip accesses happen when the game expects them. [How time is kept](architecture/time.md)

**Note first, draw later.** While the game runs, the video chip's state is only written down, line by line. The RSP draws the whole picture afterwards, while the processor is already on the next one. [From video chip to notes](video/vdp.md)

**Do not cut corners on the output.** All six FM channels are computed at the chip's own 53,267 samples a second. Speed is not meant to be bought with picture or sound. [Sound](sound.md)

## Where it stands

:::caution[In development, no game is ready yet]

Version 0.2.6 is an early one. Most games start, and many lose nothing in a short test. Demanding ones still lose pictures and sound, and longer play is mostly untested. No game counts as finished yet.

It has not run on a real console either. Every speed on this site was measured in [ares](https://ares-emu.net/), a PC emulator of the N64. It counts the clocks of the processor and the RSP, caches included. It does not count the RDP's load, nor the waiting when several chips want the memory at once. A real console will be slower, and nobody knows yet by how much.

:::

The [results](results.md) have the measurements and what they leave out, [compatibility](/compatibility) has the list of games, and [known gaps](known-gaps.md) says what is wrong or missing.

## Where to go from here

- To play something: [Getting started](getting-started.md)
- To understand the whole in ten minutes: [System overview](architecture/overview.md), then [One frame, start to finish](architecture/frame.md)
- To change something: [Building](building.md) and [Testing](testing.md)
