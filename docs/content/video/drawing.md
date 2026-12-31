---
sidebar_label: Drawing on the RSP and RDP
description: How the RSP draws a frame in four steps, and how the RDP applies the colours.
---

# Drawing on the RSP and RDP

The RSP is a small vector processor that runs at 62.5 MHz and works on eight numbers at a time. It has 4 KB of memory for code and 4 KB for data. It can't access main memory directly, only copy blocks to and from it. That suits a tile-based video chip well, because the work divides naturally into small blocks.

## Preparing the work

`src/draw.c` runs on the CPU and turns the [line records](vdp.md) into display lists for the RSP. For each line, it works out where the pixels of plane A, plane B and the window are stored. Tile rows that haven't been decoded yet are added to a separate list.

Decoded rows are kept from one frame to the next, and are only decoded again if their tile numbers or tiles have changed. To detect that, the emulator uses 64 bits, one for each kilobyte of video memory, which are set by every write. In a scrolling level, most rows are already available.

## Four steps on the RSP

```mermaid title="The four steps of the drawing microcode"
flowchart TB
  V[(Video memory)]:::mem --> C[1. Copy<br/>changed 1 KB blocks]:::rsp
  C --> VC[(Copy for the RSP)]:::mem
  VC --> S[2. Tile rows<br/>decode to pixels]:::rsp
  S --> R[(Decoded rows,<br/>cached)]:::mem
  VC --> P[3. Sprites<br/>8 lines at a time]:::rsp
  P --> L[(Sprite layer)]:::mem
  R --> M[4. Lines<br/>combine the layers]:::rsp
  L --> M
  M --> O[(One byte per pixel)]:::mem
```

1. **Copy.** The game has to be able to write to video memory again as soon as possible. The RSP updates its own copy of video memory and then sends a signal. Only a write that comes before that signal has to wait.
2. **Tile rows.** Tiles are stored with four bits per pixel. The RSP decodes them to one byte per pixel and adds the palette and priority.
3. **Sprites** are drawn into a separate layer with the original limits: 20 sprites and 320 pixels per line in the 320-pixel mode, 16 sprites and 256 pixels in the 256-pixel mode. Sprites that come first in the list are drawn on top.
4. **Lines.** Plane B, plane A or the window, and the sprites are combined by priority, eight pixels at a time. Shadow and highlight are applied here too.

In these layers, each pixel is one byte:

| Bits | Name | Meaning |
| --- | --- | --- |
| 7 | priority | goes in front of layers without it |
| 6 | solid | set when the colour isn't 0 |
| 5 and 4 | palette | one of four |
| 3 to 0 | colour | one of 16 in that palette |

Colour 0 is transparent and is stored as a zero byte. This way, the RSP needs only simple comparisons to test whether a pixel is visible and which layer is in front.

## Graphics that change during active display

A frame is drawn after it has ended, but some games write tiles while they are still being displayed. Most often they load the next tiles slightly too early or too late, and a few games do it on purpose. `src/mid.c` records the line of the first such write to each kilobyte of video memory, and saves the old contents if no other copy has them. At the end of the frame, it checks whether any of the changed graphics were visible above the line where they changed. Usually none were, and nothing more has to be done.

If some were, the frame is drawn in two parts: the lines above the change with the old graphics, and the rest with the new ones. There is only one split per frame. A long copy or a loop on the 68000 changes one tile after the other, 16 to 18 bytes per line, so `mid.c` works out the line at which each tile changed and where the frame shows it. The split goes to the line that is right for most of them. A tile that is only visible after its change, but lies above the split, gets its new contents there too. Anything a copy writes after the end of active display doesn't show in that frame.

This was tested with the 190 game files that do this at all, for 600 frames each, against a version that draws every line with the memory as it was at that line. Compared with one line for each kilobyte, the number of wrong pixels fell from 944,000 to 428,000.

## Applying colours on the RDP

The RSP's output consists of colour *indices*: 0 to 63, plus 64 for shadow or 128 for highlight. The RDP can look up indices in a palette while it copies a rectangle, and that is all it is used for.

```mermaid title="Applying the palette, six lines at a time"
flowchart LR
  N[(Colour indices)]:::mem -->|2 KB| T[Texture memory<br/>lower half]:::rdp
  P[(Palettes)]:::mem -->|64 or 192 colours| U[Texture memory<br/>upper half]:::rdp
  T --> C[Copy a rectangle]:::rdp
  U --> C
  C --> F[(Framebuffer<br/>16 bits per pixel)]:::mem
```

The RDP has 4 KB of texture memory. Half of it holds the palette, and the other half holds six lines of 320 pixels. When a colour changes during the frame, the command list loads a new palette and starts a new rectangle at that line. A sky with a different colour on every line therefore needs a few extra RDP commands and no extra work on the RSP.

## Instruction scheduling

The RSP can execute one scalar and one vector instruction in the same cycle, if they are next to each other and neither has to wait for a result. Ordering hundreds of instructions this way by hand isn't practical. `tools/rspopt.cpp` does it with a random search and a model of the RSP's pipeline. Its results are in `rsp/opt/`. The microcode can also be built without them, to check that both versions draw the same image.
