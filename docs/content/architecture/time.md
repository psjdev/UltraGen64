---
sidebar_label: How time is kept
description: Clock counting, catching up between the 68000 and the Z80, and interrupts on the right clock.
---

# How time is kept

Genesis games are written against the clock. They change colours in the middle of the picture, race the beam, and feed the sound chip one sample at a time. So the emulator does not ask "is it roughly time?", it counts.

## One clock to compare them all

All chips of a Genesis run from one master clock of 53.69 MHz. Every time in the emulator is a number of master clocks since the start of the frame.

| Unit | Master clocks |
|---|---:|
| one clock of the 68000 | 7 (7.11 with memory refresh) |
| one clock of the Z80 | 15 |
| one sample of the FM chip | 1,008 |
| one line | 3,420 |
| one frame of 262 lines | 896,040 |

The odd 7.11 is a detail that matters. The 68000 loses 2 clocks in 128 to the refreshing of its memory, and a few more when the Z80 reads the cartridge. The emulator adds up those reads and slows the 68000 of the next frame accordingly.

## The 68000 leads, the Z80 follows

The 68000 runs in slices: up to the next line interrupt, the vertical blank, or the end of the frame. The Z80 only runs when somebody could tell that it has fallen behind.

```mermaid title="The Z80 catches up when the two could notice each other"
sequenceDiagram
  participant M as 68000
  participant Z as Z80
  participant F as FM chip
  Note over M,Z: both at clock 0
  M->>M: runs 40,000 clocks alone
  M->>Z: wants to read the sound memory
  Note over Z: runs up to the 68000's clock
  Z->>F: writes, each with its own clock
  Z-->>M: the byte, as it is at that moment
  M->>M: goes on alone
```

These bring the Z80 up to date:

- the 68000 reads or writes the Z80's memory or the FM chip
- it takes or returns the Z80's bus, or resets it
- it starts a copy from memory into the video chip, because the Z80 has to wait for the cartridge while that runs
- the picture ends, the line after it ends, or the frame ends

Between those moments the two are independent, so the order in which they are run cannot be seen. Running each for a long stretch is much faster than taking turns, because the caches keep one program's code.

## Stopping on the right clock

Translated code comes in [stretches](../processors/m68k.md) of up to 48 instructions, but a slice can end after any of them. Each stretch therefore starts with a check: are there enough clocks left to begin its last instruction?

```mermaid title="Entering a stretch of translated code"
flowchart TD
  A[Enter the stretch]:::cpu --> B{Clocks enough<br/>for all of it?}:::cpu
  B -->|yes| C[Run it, subtract<br/>the clocks at its end]:::cpu
  C --> D[Next stretch]:::cpu
  B -->|no| E[Put a jump out into the code<br/>where the clocks run out]:::cpu
  E --> F[Run up to there]:::cpu
  F --> G[Put the old code back<br/>and leave]:::cpu
```

The check costs three instructions for a whole stretch, where counting each instruction would cost one apiece. When the clocks don't suffice, the code itself is changed for a moment, so that it leaves in the right place.

## Interrupts

When the game's own write lets a waiting interrupt through, a real 68000 runs one more instruction first. Some games depend on it. The emulator ends the slice at such a write, runs that one instruction in the interpreter, and then takes the interrupt.

## Waiting costs nothing

Games spend much of their time waiting for the vertical blank in a loop. The translator recognises small loops that only read memory or a chip's status. It then works out how long nothing can change, and moves the clock there at once, in whole turns of the loop. The game sees the same clock as if it had waited.

Other games wait in larger loops. Some ask for the controllers over and over, and some call a routine that looks into the Z80's memory. These loops are found while the game runs, by `src/wait.c`. When the 68000 comes back to such a place, the interpreter runs one turn and notes every access. If the turn ends exactly as it began, memory included, every turn up to the next event must be the same, so they are left out. What the chips would have noticed of them is still done, at its time.

## Measured, not guessed

Where on a line things happen was measured on [Nuked-MD](https://github.com/nukeykt/Nuked-MD), an emulator rebuilt from photographs of Sega's chips. The programs that measure are in `tests/beam`, and the numbers are at the top of `src/md.h`:

| Event | Master clocks into the line |
|---|---:|
| vertical interrupt (first line after the picture) | 58 |
| status stops reporting the horizontal blank | 100 |
| line counter steps on, line interrupts come | 2,690 |
| status reports the horizontal blank | 2,905 |
