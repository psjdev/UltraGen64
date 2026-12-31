---
description: How FM synthesis runs on the RSP, how the PSG and samples are handled, and how audio stays in sync with the game.
---

# Sound

A Genesis has two sound chips. The YM2612 has six FM channels, and the sixth can play samples instead. The PSG, inherited from the Master System, adds three square waves and noise.

```mermaid title="How sound data flows through the emulator"
flowchart LR
  P[68000 and Z80]:::cpu -->|FM registers,<br/>with their time| Q[(Commands)]:::mem
  P -->|samples| D[(One value<br/>per sample)]:::mem
  P -->|PSG registers| W[PSG<br/>synthesis]:::cpu
  W --> D
  Q --> R[FM synthesis<br/>and mixing]:::rsp
  D --> R
  R --> B[(Audio<br/>buffers)]:::mem
  B --> A[Audio interface]:::ext
```

## Register writes become commands

The RSP synthesises a whole frame of audio at once, after the game code for that frame has run. It therefore needs to know the state of the registers at each sample. `src/sound.c` turns every register write into a command that changes one value in the synthesiser, and adds commands such as "now generate 37 samples" in between.

The CPU also does the calculations behind the registers. For example, it converts a frequency into a phase step per sample, and an envelope rate into a table index. That leaves only the inner loop for the RSP.

Some things can't wait until the end of the frame. The FM chip has two timers that sound drivers read to keep the tempo. The CPU computes them exactly to the cycle.

## FM synthesis on the RSP

The RSP's vector registers hold eight numbers, and the FM chip has six channels that all perform the same calculations. Each channel gets its own vector lane, so a single instruction processes all six.

```mermaid title="Computing one FM sample"
flowchart TB
  A[Advance the phase<br/>of each operator]:::rsp --> B[Operators 1 and 3<br/>six channels at once]:::rsp
  B --> C[Operators 2 and 4<br/>modulated by the others]:::rsp
  C --> D[Mix by algorithm<br/>to left and right]:::rsp
  D --> E[Add the PSG<br/>and the samples]:::rsp
  E --> F{Every third<br/>sample?}:::rsp
  F -->|yes| G[Update all 24 envelopes]:::rsp
  F -->|no| A
  G --> A
```

Each channel has four operators that are connected in one of eight ways, called *algorithms*. Vector lanes can't branch separately, so each connection is a mask per channel that is either all ones or all zeros, and every channel runs the same instructions. Two operators are computed at the same time, so that the table lookups for one fill the time the other spends waiting.

The synthesis runs at the chip's own rate of 53,267 samples per second. It uses the same tables and rounding as the chip, and also reproduces the small step around zero in its output, which is part of its characteristic gritty sound. The RSP's output matches a reference version in C bit for bit.

## The PSG

The PSG is synthesised on the CPU. A square wave only changes at its edges, so only the edges are computed. Each one is placed at its exact position between two samples, which avoids most of the high-pitched artefacts (aliasing) that sampled square waves usually have. The result is sent to the RSP in the same stream as the samples for channel 6.

## Staying in sync

The N64 displays 59.83 frames per second and the Genesis 59.92. The audio follows the video, so it plays 0.15% slower than on the original. That is far too little to hear.
