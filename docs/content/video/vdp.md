---
sidebar_label: The video chip (VDP)
description: How the state of the Genesis' video chip is recorded for each line while the game runs.
---

# The video chip (VDP)

The video chip of the Genesis (the VDP) has 64 KB of memory, 64 colours and 24 registers. The game can change all of them at any time, even in the middle of a frame. `src/vdp.c` emulates what the game sees of the chip: its ports, DMA copies, status register and interrupts. It doesn't draw anything. It only records the information needed to draw the frame later.

## One record per line

Each line of the frame has a 16-byte record. It holds the scroll positions of both planes, the area covered by the window, and which plane layout and palette to use. The records are only updated when something changes.

```mermaid title="Recording changes during a frame"
sequenceDiagram
  participant G as Game
  participant V as VDP state
  participant N as Line records
  G->>V: new scroll value on line 100
  V->>N: lines 0 to 99, with the old value
  V->>V: store the new value
  G->>V: new colour on line 150
  V->>N: lines 100 to 149
  V->>N: add the colour to the list of changes
  Note over G,N: end of the frame
  V->>N: lines 150 to 223, and the sprite list
```

If a game doesn't change any registers during a frame, all records are written in one pass. If it changes something on every line, that takes 224 small updates.

**Colours** are also stored as a list: the palette at the top of the frame, followed by every change and its position. A sunset that uses a new colour on each line adds only one entry per line, not a new 64-colour palette.

**Changes apply to whole lines.** If a change would be visible on at least half of the current line, it applies to that line, otherwise to the next. This means that the emulator can't show changes in the middle of a line, or tiles that are rewritten while they are being displayed.

## Write delays

While a line is being displayed, the chip is busy reading its memory. It accepts a write from the game in only 16 slots per line (18 in the 320-pixel mode), and writing one word to video memory takes two of them. Up to four writes can be queued. The fifth makes the 68000 wait.

These delays affect how fast a game runs, and some games rely on them. The emulator keeps the times of the last four writes, finds the next free slot and adds the waiting time to the 68000's cycle count. The positions of the slots were measured with Nuked-MD.

## DMA copies

The chip can copy data by itself (DMA) while the 68000 is stopped:

| Bytes per line | 256-pixel mode | 320-pixel mode |
|---|---:|---:|
| during active display | 16 | 18 |
| during the vertical blank | 166 | 204 |

The emulator does the whole copy at once and adds the time it would have taken to the 68000's cycle count. It writes entire cache lines without first reading them from memory.

## Fast paths

Writing to video memory is the most common way for a game to access a chip. `src/fast.c` handles the usual cases without leaving the register layout of the recompiled code. The compiler is told not to use the registers that hold the 68000's registers, so nothing has to be saved. Everything unusual is handled by `vdp.c`.

Next: [how the frame is drawn](drawing.md).
