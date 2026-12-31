---
sidebar_label: System overview
description: The parts of UltraGen64, which chip each one runs on, and what they hand to each other.
---

# System overview

The emulator is a pipeline with four stations. The main processor runs the game and writes notes about the picture and the sound. The RSP turns the notes into pixels and samples. The RDP gives the pixels their colours. Two small chips, the video and audio interfaces, show and play the result.

```mermaid title="The parts and what they hand on"
flowchart TB
  subgraph CPU [VR4300 main processor]
    J[68000 translator]:::cpu
    Z[Z80 translator]:::cpu
    V[Video chip's state]:::cpu
    S[Sound registers and PSG]:::cpu
  end
  J -->|port writes, DMA| V
  J -->|shared bus| Z
  Z -->|register writes| S
  J -->|register writes| S
  V --> FN[(Picture notes<br/>line by line)]:::mem
  S --> SN[(Sound commands<br/>sample by sample)]:::mem
  FN --> RV[Picture microcode]:::rsp
  SN --> RF[FM microcode]:::rsp
  RV --> PX[(Colour numbers<br/>one byte a pixel)]:::mem
  PX --> RD[Palette lookup]:::rdp
  RD --> FB[(Three framebuffers)]:::mem
  RF --> AB[(Ring of six<br/>sound buffers)]:::mem
  FB --> VI[Television]:::ext
  AB --> AI[Loudspeaker]:::ext
```

Everything between two stations lies in memory, so each can work at its own pace. That is what lets the three chips work at once.

## What a frame may cost

The N64 shows 60 pictures a second. That leaves each chip this much time for one of them:

| Chip | Clock | Clocks a picture | What it does with them |
|---|---:|---:|---|
| VR4300 | 93.75 MHz | 1,562,000 | runs both programs, keeps the video chip's state, adds up the PSG |
| RSP | 62.5 MHz | 1,043,000 | draws the planes and sprites, then computes the FM sound |
| RDP | 62.5 MHz | 1,043,000 | looks up the colour of each pixel |

A Genesis' 68000 runs at 7.67 MHz and does about 126,000 clocks in the same time. So the main processor has roughly twelve clocks for each clock of the 68000, and everything else has to fit in there too. An interpreter would not.

## Where things are in the source

```mermaid title="The source files by station"
flowchart LR
  MAIN[main.c<br/>start, buffers, pacing]:::cpu --> MD[md.c<br/>memory map, order of a frame]:::cpu
  MD --> JIT[jit.c, jit_entry.S<br/>68000]:::cpu
  MD --> ZJ[z80jit.c, z80_entry.S<br/>Z80]:::cpu
  MD --> VDP[vdp.c, fast.c, bulk.c<br/>video chip]:::cpu
  MD --> SND[sound.c<br/>FM registers, PSG]:::cpu
  VDP --> DRAW[draw.c<br/>lists for the RSP]:::cpu
  DRAW --> RV[rsp_vdp.S]:::rsp
  SND --> RF[rsp_fm.S]:::rsp
  RV --> RCP[rcp.c<br/>order of the work, RDP lists]:::rdp
```

| Files in `src/` | Job |
|---|---|
| `main.c` | starts everything, holds the picture and sound buffers, decides what happens when a frame is late |
| `md.c`, `lines.c` | the Genesis' memory map, controllers, and the order in which everything runs within a frame |
| `jit.c`, `jit_entry.S`, `mips.h` | the 68000 translator and its assembly glue |
| `m68k.c`, `z80.c` | the interpreters: the slow path on the N64, the only path in the PC build |
| `z80jit.c`, `z80_entry.S` | the Z80 translator |
| `pages.c` | cartridges above 2 MB, fetched piece by piece |
| `cart.c` | battery memory, EEPROM chips, bank switching, extra controller sockets |
| `copies.c` | wrong checksums, and boards of unlicensed cartridges: chips that answer with a number, and parts of the ROM that change places |
| `svp.c` | a board with a processor of its own, the SVP of Virtua Racing: its program, its memory and the ways both processors see it |
| `svpjit.c` | translates the SVP's program into VR4300 code |
| `vdp.c`, `vdp_queue.h`, `fast.c`, `bulk.c` | the video chip as programs see it, with short cuts for common writes |
| `mid.c` | graphics that change while the picture is shown |
| `draw.c`, `rsp_vdp.S` | the picture: work lists, and the RSP code that carries them out |
| `sound.c`, `rsp_fm.S`, `fm.h` | the sound: register writes become commands, the RSP code synthesises |
| `rcp.c` | which job the RSP does next, and the RDP's command lists |
| `render_ref.c`, `fmref.c` | the same drawing and synthesis in plain C, as the reference for [the tests](../testing.md) |
