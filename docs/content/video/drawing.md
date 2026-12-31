---
sidebar_label: Drawing on the RSP and RDP
description: From notes to pixels in four RSP steps, and how the RDP adds the colours.
---

# Drawing on the RSP and RDP

The RSP is a small vector processor: 62.5 MHz, eight numbers at a time, 4 KB for code and 4 KB for data. It cannot reach the main memory directly, only copy pieces of it. That suits a video chip from the tile era very well, because all of its work is small pieces.

## Lists first

`src/draw.c` runs on the main processor and turns the notes into work lists. For every line it works out where the pixels of plane A, plane B and the window will be found. Rows of tiles that are not unpacked yet go on a list.

Rows are kept from one picture to the next. A row is unpacked again only if its tile numbers or its tiles have changed. The emulator knows that from 64 bits, one for each kilobyte of video memory, that are set by every write. In a scrolling level most rows are already there.

## Four steps on the RSP

```mermaid title="The drawing program, step by step"
flowchart TB
  V[(Video memory)]:::mem --> C[1. Copy<br/>the kilobytes that changed]:::rsp
  C --> VC[(Private copy)]:::mem
  VC --> S[2. Strips<br/>unpack rows of tiles]:::rsp
  S --> R[(Rows of pixels,<br/>kept for later)]:::mem
  VC --> P[3. Sprites<br/>8 lines at a time]:::rsp
  P --> L[(Sprite layer)]:::mem
  R --> M[4. Lines<br/>put the layers together]:::rsp
  L --> M
  M --> O[(One byte a pixel)]:::mem
```

1. **Copy.** The program must be free to write to the video memory again as soon as possible. The RSP brings a private copy up to date and gives a signal. Only a write that comes before the signal has to wait.
2. **Strips.** A tile has four bits a pixel. They are unpacked to a byte each, with the palette and the priority added.
3. **Sprites** go into a layer of their own, with the chip's limits: 20 sprites and 320 pixels a line in the wide mode, 16 and 256 in the other. Who comes first in the list stays on top.
4. **Lines.** Plane B, plane A or the window, and the sprites are put together by priority, eight pixels at a time. Shadow and highlight are decided here too.

A pixel in the layers is one byte:

| Bits | Name | Meaning |
| --- | --- | --- |
| 7 | priority | goes in front of layers without it |
| 6 | solid | set when the colour isn't 0 |
| 5 and 4 | palette | one of four |
| 3 to 0 | colour | one of 16 in that palette |

Colour 0 is transparent and is stored as a zero byte. With that, "is there something?" and "who is on top?" become simple comparisons for a vector unit.

## Graphics that change on the way down

The picture is drawn at its end, but some games write tiles while the TV is still showing it: most often they load the next ones a little too early or late, and a few do it on purpose. `src/mid.c` notes the line of the first such write to each kilobyte, and what was there before if no copy has it. When the picture is over, it looks up which of these kilobytes are seen above their line. Mostly none is, and nothing more happens.

If one is, the picture is drawn in two parts. The RSP runs once for the lines above the change, with the old contents, and once for the rest. There is only one cut. A long copy or a loop of the 68000 changes one cell after the other, 16 to 18 bytes a line, so `mid.c` works out the line of each cell's change, and where the picture shows the cell. The cut goes to the line that is right for most of them. A cell that is seen only after its change, but lies above the cut, is given its new contents there too. What a copy writes after the end of the picture does not show in it.

Tested with the 190 games that do this at all, 600 pictures each, against a picture drawn line by line: the dots that are wrong fell from 944,000 to 428,000 compared with one line for each KB.

## The RDP adds the colours

What the RSP leaves behind are colour *numbers*: 0 to 63, plus 64 in shadow, plus 128 when highlighted. The N64's graphics chip can look up numbers in a palette while it copies a rectangle, and that is all it is asked to do.

```mermaid title="Six lines at a time through the RDP"
flowchart LR
  N[(Colour numbers)]:::mem -->|2 KB| T[Texture memory<br/>lower half]:::rdp
  P[(Palettes)]:::mem -->|64 or 192 colours| U[Texture memory<br/>upper half]:::rdp
  T --> C[Copy a rectangle]:::rdp
  U --> C
  C --> F[(Framebuffer<br/>16 bits a pixel)]:::mem
```

The RDP has 4 KB of texture memory, half of it for the palette. The other half holds six lines of 320 pixels. When a colour changes in the middle of the picture, the list just contains another palette and starts a new rectangle at that line. So a sky with a new colour on every line costs the RDP some small extra commands, and the RSP nothing.

## Scheduled by a program

The RSP can start a scalar and a vector instruction in the same clock, if they are next to each other and don't wait for a result. Arranging hundreds of instructions like that by hand is hopeless. `tools/rspopt.cpp` does it by random search with a model of the chip's pipeline, and its results are in `rsp/opt/`. The source can still be built without them, to check that both give the same picture.
