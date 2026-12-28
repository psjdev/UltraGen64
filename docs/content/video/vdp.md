---
sidebar_label: The video chip
description: How the state of the Genesis' video chip is noted line by line while the game runs.
---

# The video chip

The Genesis' video chip (VDP) has 64 KB of memory, 64 colours, and 24 registers that the game can change at any time, also in the middle of the picture. `src/vdp.c` plays the chip as the program sees it: ports, copies, status, interrupts. It draws nothing. It writes down what a drawing will need.

## Notes, line by line

Each line of the picture gets 16 bytes: where both planes are scrolled to, which part the window covers, which layout and palette apply. The notes are only brought up to date when something changes.

```mermaid title="A register changes in the middle of the picture"
sequenceDiagram
  participant G as Game
  participant V as Video chip's state
  participant N as Notes
  G->>V: new scroll value on line 100
  V->>N: lines 0 to 99, with the old value
  V->>V: take over the new value
  G->>V: new colour on line 150
  V->>N: lines 100 to 149
  V->>N: add the colour to the list of changes
  Note over G,N: end of the picture
  V->>N: lines 150 to 223, and the sprite list
```

A game that leaves its registers alone costs one pass per picture. A game that changes something on every line costs 224 small ones.

**Colours** are a list too: the palette at the top of the picture, and then each change with its place. Games that paint a sunset with a new colour on every line only add an entry per line, not a palette of 64.

**A change is seen by whole lines.** If at least half of the line would show it, it counts for this line, otherwise for the next. A change in the middle of a line is the one thing that this scheme cannot show. The same goes for tiles and sprite lists that are rewritten while they are on screen.

## Writes that have to wait

While the picture is drawn, the chip is busy reading its memory. It accepts a write from the program only in 16 places of a line, or 18 in the wide mode, and a word of video memory needs two of them. Four writes can queue up. With the fifth, the 68000 stands still.

Games feel this, and some are timed by it. The emulator keeps the times of the last four writes, finds the next free place, and charges the 68000 for the wait. The places were measured on Nuked-MD.

## Copies

The chip can fetch data by itself (DMA), while the 68000 stands still:

| Bytes a line | 256 wide | 320 wide |
|---|---:|---:|
| while the picture is drawn | 16 | 18 |
| in the blank | 166 | 204 |

The emulator copies everything at once and takes the time off the 68000's clocks. The copy writes whole cache lines without reading them from memory first.

## Short cuts

A write to the video memory is the most frequent thing that a game does to a chip. `src/fast.c` handles the usual case without leaving the translated code's registers. The compiler is told not to touch the registers that hold the 68000's, so nothing has to be saved. Whatever is unusual goes the long way through `vdp.c`.

Next: [how the notes become a picture](drawing.md).
