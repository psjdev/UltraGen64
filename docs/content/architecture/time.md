---
sidebar_label: Timing
description: How the emulator counts cycles, keeps the 68000 and the Z80 in sync, and delivers interrupts on time.
---

# Timing

Genesis games depend on exact timing. They change colours partway down the screen and send audio to the sound chip one sample at a time. The emulator therefore counts every cycle.

## A common clock

All chips in a Genesis derive their clock from one 53.69 MHz master clock. The emulator measures time in master clock cycles since the start of the frame.

| Unit | Master clock cycles |
|---|---:|
| one 68000 cycle | 7 (7.11 with memory refresh) |
| one Z80 cycle | 15 |
| one FM sample | 1,008 |
| one line | 3,420 |
| one frame of 262 lines | 896,040 |

The 7.11 comes from memory refresh, which costs the 68000 2 of every 128 cycles. It also loses a few cycles whenever the Z80 reads from the cartridge. The emulator adds up those reads and slows down the 68000 by that amount in the next frame.

## Keeping the 68000 and the Z80 in sync

The 68000 runs in time slices that end at the next horizontal interrupt, the vertical blank or the end of the frame. The Z80 only runs when the 68000, or the hardware, could notice that it has fallen behind.

```mermaid title="The Z80 catches up when the 68000 needs it"
sequenceDiagram
  participant M as 68000
  participant Z as Z80
  participant F as FM chip
  Note over M,Z: both at cycle 0
  M->>M: runs 40,000 cycles
  M->>Z: reads the Z80's memory
  Note over Z: runs up to the 68000's time
  Z->>F: writes, each at its own time
  Z-->>M: the correct byte for that moment
  M->>M: continues
```

The Z80 catches up when:

- the 68000 reads or writes the Z80's memory or the FM chip
- the 68000 requests or releases the Z80's bus, or resets the Z80
- the 68000 starts a DMA copy from memory to the video chip, because the Z80 can't access the cartridge during the copy
- the visible area ends, the line after it ends, or the frame ends

Between those points the two CPUs can't affect each other, so the order in which they run makes no difference. Running each for a long time is much faster than switching often, because the caches then hold only one program's code.

## Stopping on the right cycle

Recompiled code is organised in [blocks](../processors/m68k.md) of up to 48 instructions, but a time slice can end after any instruction. Each block therefore begins by checking whether there are enough cycles left to start its last instruction.

```mermaid title="Cycle check at the start of a block"
flowchart TD
  A[Enter the block]:::cpu --> B{Enough cycles left<br/>for the whole block?}:::cpu
  B -->|yes| C[Run it, then subtract<br/>its cycles]:::cpu
  C --> D[Next block]:::cpu
  B -->|no| E[Patch in an exit<br/>where the cycles run out]:::cpu
  E --> F[Run up to there]:::cpu
  F --> G[Restore the code<br/>and exit]:::cpu
```

This check takes three instructions per block, while counting cycles for every instruction would cost at least one each. If there aren't enough cycles left, the block is patched for a moment so that it exits in the right place.

## Interrupts

When the game enables a pending interrupt by writing to a register, a real 68000 executes one more instruction before taking it, and some games depend on this. The emulator ends the time slice at such a write, runs one instruction in the interpreter, and then takes the interrupt.

## Skipping idle loops

Games spend much of their time in loops that wait for the vertical blank. The recompiler recognises small loops that only read memory or a chip's status. It works out how long the value can't change and moves the clock forward by that many whole iterations. To the game, it looks as if it had waited.

Other games use longer idle loops, for example ones that keep reading the controllers or call a function that checks the Z80's memory. `src/wait.c` finds these while the game runs. When the 68000 returns to the same place, the interpreter runs one iteration and records every access. If the iteration ends in exactly the state it started in, including memory, every further iteration up to the next event must be the same and can be skipped. Side effects on the chips are still applied at the right time.

## Where the numbers come from

The position of events within a line was measured with [Nuked-MD](https://github.com/nukeykt/Nuked-MD), an emulator based on photos of Sega's chips. The test programs are in `tests/beam`, and the numbers are at the top of `src/md.h`:

| Event | Master clock cycles into the line |
|---|---:|
| vertical interrupt (first line after the visible area) | 58 |
| status register stops reporting the horizontal blank | 100 |
| line counter increments, horizontal interrupts occur | 2,690 |
| status register reports the horizontal blank | 2,905 |
