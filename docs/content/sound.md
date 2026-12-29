---
description: FM synthesis on the RSP, the tone generator, samples, and how they stay in step with the program.
---

# Sound

A Genesis has two sound chips. The YM2612 makes six voices by frequency modulation (FM), and its sixth channel can play samples instead. The PSG, inherited from the Master System, adds three square waves and noise.

```mermaid title="From a register write to the loudspeaker"
flowchart LR
  P[68000 and Z80]:::cpu -->|FM registers,<br/>with their clock| Q[(Commands)]:::mem
  P -->|samples| D[(One value<br/>a sample)]:::mem
  P -->|PSG registers| W[Add up the<br/>square waves]:::cpu
  W --> D
  Q --> R[FM synthesis<br/>and mixing]:::rsp
  D --> R
  R --> B[(Ring of<br/>buffers)]:::mem
  B --> A[Audio interface]:::ext
```

## Commands, not registers

The RSP computes a whole frame of sound at once, after the program has run. So it needs to know what the registers were at each sample. `src/sound.c` turns every write into a command that changes one value in the synthesiser's state, and puts "now make 37 samples" in between.

The main processor also does the arithmetic behind the registers. A frequency becomes a step per sample, a rate becomes an index into a table. The RSP is left with the plain loop.

Some things cannot wait for the end of the frame. The FM chip has two timers, and music programs read them to keep the tempo. Those are worked out on the main processor, to the clock.

## Six channels, one instruction

FM synthesis suits the RSP remarkably well. Its vector registers hold eight numbers, and the chip has six channels that all do the same thing. Each channel is a lane.

```mermaid title="One sample of the FM chip"
flowchart TB
  A[Phase of each operator<br/>moves on]:::rsp --> B[Operators 1 and 3<br/>six channels at once]:::rsp
  B --> C[Operators 2 and 4<br/>hear the others]:::rsp
  C --> D[Add up by algorithm,<br/>left and right]:::rsp
  D --> E[Add the PSG<br/>and the samples]:::rsp
  E --> F{Third sample?}:::rsp
  F -->|yes| G[Move all 24 envelopes]:::rsp
  F -->|no| A
  G --> A
```

A channel has four operators, wired up in one of eight ways, the *algorithms*. Lanes cannot branch separately. So each connection is a mask per channel, all ones or all zeros, and every channel runs the same instructions. Two operators are computed side by side, so that one's table lookups fill the other's waits.

It runs at the chip's own rate of 53,267 samples a second, with its tables, its rounding, and the slight step around zero that gives the real chip its grit. The program does the same as the reference in C, bit for bit.

## The tone generator

The PSG is computed on the main processor. A square wave is silence between two edges, so only the edges are worked out. Each is put at its exact place between two samples, which avoids most of the whistling that square waves get from being sampled. The result travels to the RSP in the same stream as the samples for channel 6.

## Keeping in step

An N64 shows 59.83 pictures a second and a Genesis 59.92. The sound follows the picture, so it plays a hair slower than on the original. The difference is 0.15%, far below what an ear can tell.
