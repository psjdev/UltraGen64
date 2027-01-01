---
sidebar_label: Drawing on the RSP and RDP
description: How the RSP prepares and draws a frame, and how the RDP applies the colours.
---

# Drawing on the RSP and RDP

The RSP is a small vector processor that runs at 62.5 MHz and works on eight numbers at a time. It has 4 KB of memory for code and 4 KB for data. It can't access main memory directly, only copy blocks to and from it. That suits a tile-based video chip well, because the work divides naturally into small blocks.

## Preparing the work

The CPU does little here. `src/draw.c` passes on the [line records](vdp.md) and makes the sprite list. The rest is done by a small RSP program of its own, `src/rsp_plan.S`, which runs before the drawing microcode and then loads it.

First it updates the RSP's copy of video memory. The game has to be able to write to video memory again as soon as possible, so the RSP sends a signal when the copy is complete, and only a write that comes before that signal has to wait. The CPU marks every kilobyte that was written. The RSP compares each of them with its old copy and notes which 32-byte pieces are really different. One piece is one tile, or 16 entries of a tile map.

Then it goes through the line records and works out where the pixels of plane A, plane B and the window are stored. Decoded tile rows are kept from one frame to the next, and are only decoded again where their tile numbers or tiles have changed. The RSP keeps the table of these rows itself. In a scrolling level, most rows are already available. The result is two display lists: the parts of rows that have to be decoded, and the place of each layer on each line.

Some games scroll the planes in columns, where each pair of tiles has its own height. For those frames, another program, `src/rsp_cols.S`, runs as soon as the copy is complete. It works from copies of the lines and column heights, so the game doesn't have to wait for it. It draws these lines of a plane into a layer of their own: it lists which columns show which tiles on which lines, joins neighbours that stand at the same height, and passes on the place of each line. Lines whose columns all have the same height are treated like any other.

If such a plane is also shifted sideways by a very different amount on every line, as in the wavy backgrounds of Red Zone, almost every line would need tiles of its own. Then `src/rsp_gather.S` puts these lines together from the decoded tile rows, in pieces of 16 pixels. Each copy from main memory brings a piece of two lines. It runs after the tile rows are ready.

Only the interlaced mode with double height, which very few games use, isn't handled by these programs. For that, `draw.c` makes the same two lists on the CPU.

## Five steps

```mermaid title="From video memory to pixels"
flowchart TB
  V[(Video memory)]:::mem --> C[1. Prepare<br/>update the copy, make the lists]:::rsp
  C --> VC[(Copy for the RSP)]:::mem
  VC --> S[2. Tile rows<br/>decode to pixels]:::rsp
  S --> R[(Decoded rows,<br/>cached)]:::mem
  VC --> P[3. Sprites<br/>8 lines at a time]:::rsp
  P --> L[(Sprite layer)]:::mem
  R --> M[4. Lines<br/>combine the layers]:::rsp
  L --> M
  M --> O[(One byte per pixel)]:::mem
  O -.-> Q[5. Colours<br/>palettes and RDP commands]:::rsp
```

1. **Prepare**, as described above.
2. **Sprites** are drawn into a separate layer by `src/rsp_sprites.S`, one after the other in the order of the list. The RSP fetches all tiles of a sprite at once and draws it eight lines at a time: it fetches that part of the layer, puts the sprite behind the pixels that are already there, and writes it back. The next eight lines are already on their way while it works. Small tables count the sprites and pixels of every line, because the original has limits: 20 sprites and 320 pixels per line in the 320-pixel mode, 16 sprites and 256 pixels in the 256-pixel mode. If the frame has no sprites, this program isn't loaded.
3. **Tile rows.** Tiles are stored with four bits per pixel. The RSP decodes them to one byte per pixel and adds the palette and priority.
4. **Lines.** Plane B, plane A or the window, and the sprites are combined by priority, eight pixels at a time. Frames with shadow and highlight have a loop of their own. It handles 16 pixels at a time with bit logic instead of comparisons, and skips the sprite part for every 32 pixels that no sprite touches. Lines on which no sprite can change the brightness have a shorter loop, too.
5. **Colours.** A last program, `src/rsp_colors.S`, makes the palettes and the command list for the RDP, see [below](#applying-colours-on-the-rdp).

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

If some were, the frame is drawn in two parts: the lines above the change with the old graphics, and the rest with the new ones. There is only one split per frame. Columns that scroll separately are marked with the part that shows them, so that the RSP doesn't unpack them twice. A long copy or a loop on the 68000 changes one tile after the other, 16 to 18 bytes per line, so `mid.c` works out the line at which each tile changed and where the frame shows it. The split goes to the line that is right for most of them. A tile that is only visible after its change, but lies above the split, gets its new contents there too. Anything a copy writes after the end of active display doesn't show in that frame.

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

The RDP has 4 KB of texture memory. Half of it holds the palette, and the other half holds six lines of 320 pixels. When a colour changes during the frame, the command list loads the changed part of the palette and starts a new rectangle at that line.

The CPU only notes each colour change in 16 bits, together with the line it belongs to. The RSP goes through these notes after the drawing, converts the colours to the format of the RDP, eight at a time, and writes the command list. If nothing changes during the frame and the palette is the same as two frames ago, the old command list is used again.

## Instruction scheduling

The RSP can execute one scalar and one vector instruction in the same cycle, if they are next to each other and neither has to wait for a result. Ordering hundreds of instructions this way by hand isn't practical. `tools/rspopt.cpp` does it with a random search and a model of the RSP's pipeline. Its results are in `rsp/opt/`. The microcode can also be built without them, to check that both versions draw the same image.
