---
sidebar_label: System overview
description: The parts of UltraGen64, which chip each one runs on, and how data flows between them.
---

# System overview

The emulator works like a pipeline. The CPU runs the game and records the state of the video chip and every write to the sound chips. The RSP turns those records into pixels and audio samples, and the RDP applies the colours. Two small interface chips then output the finished frame and the sound.

```mermaid title="The parts of the emulator and the data between them"
flowchart TB
  subgraph CPU [VR4300 CPU]
    J[68000 recompiler]:::cpu
    Z[Z80 recompiler]:::cpu
    V[VDP state]:::cpu
    S[Sound registers and PSG]:::cpu
  end
  J -->|port writes, DMA| V
  J -->|shared bus| Z
  Z -->|register writes| S
  J -->|register writes| S
  V --> FN[(VDP state<br/>of each line)]:::mem
  S --> SN[(Sound commands<br/>with sample times)]:::mem
  FN --> RV[Graphics microcode]:::rsp
  SN --> RF[FM microcode]:::rsp
  RV --> PX[(Colour indices<br/>one byte per pixel)]:::mem
  PX --> RD[Palette lookup]:::rdp
  RD --> FB[(Three framebuffers)]:::mem
  RF --> AB[(Ring of six<br/>sound buffers)]:::mem
  FB --> VI[Television]:::ext
  AB --> AI[Speaker]:::ext
```

Everything passed from one stage to the next is stored in memory, so the CPU, RSP and RDP can all work at the same time and at their own pace.

## Time budget per frame

The N64 displays 60 frames per second. For each frame, the chips have this much time:

| Chip | Clock | Cycles per frame | What it does |
|---|---:|---:|---|
| VR4300 (CPU) | 93.75 MHz | 1,562,000 | runs both recompiled programs, tracks the state of the video chip, synthesises the PSG |
| RSP | 62.5 MHz | 1,043,000 | draws the planes and sprites, then synthesises the FM sound |
| RDP | 62.5 MHz | 1,043,000 | converts colour indices to colours |

The 68000 in a Genesis runs at 7.67 MHz, or about 126,000 cycles in the same time. The N64's CPU therefore has roughly twelve cycles for each 68000 cycle, and everything else it does has to fit in there as well. That isn't enough for an interpreter.

## Source code

```mermaid title="The source files and how they connect"
flowchart LR
  MAIN[main.c<br/>start, buffers, pacing]:::cpu --> MD[md.c<br/>memory map, frame timing]:::cpu
  MD --> JIT[jit.c, jit_entry.S<br/>68000]:::cpu
  MD --> ZJ[z80jit.c, z80_entry.S<br/>Z80]:::cpu
  MD --> VDP[vdp.c, fast.c, bulk.c<br/>VDP]:::cpu
  MD --> SND[sound.c<br/>FM registers, PSG]:::cpu
  VDP --> DRAW[draw.c<br/>sprite list, parameters]:::cpu
  DRAW --> RV[rsp_plan.S, rsp_cols.S,<br/>rsp_sprites.S, rsp_vdp.S, rsp_gather.S, rsp_colors.S]:::rsp
  SND --> RF[rsp_fm.S]:::rsp
  RV --> RCP[rcp.c<br/>starts the RSP and the RDP]:::rdp
```

| Files in src/ | Purpose |
|---|---|
| `main.c` | startup, frame and audio buffers, and what to do when a frame is late |
| `md.c`, `lines.c` | the Genesis memory map, controllers, and the order of events within a frame |
| `jit.c`, `jit_entry.S`, `mips.h` | the 68000 recompiler and its assembly glue code |
| `cold.S` | the 68000 interpreter in assembly for code that runs for the first few times; the recompiler takes over what comes back |
| `m68k.c`, `z80.c` | the interpreters. The N64 build only uses them for rare cases, the PC build uses nothing else |
| `z80jit.c`, `z80_entry.S` | the Z80 recompiler |
| `pages.c` | cartridges larger than 2 MB, loaded page by page |
| `cart.c` | battery-backed saves, EEPROM chips, bank switching, adapters for more controllers |
| `copies.c` | games with wrong checksums, and unlicensed cartridges with protection chips or their own bank switching |
| `svp.c` | the SVP, the extra processor in the Virtua Racing cartridge, with its memory |
| `svpjit.c` | the recompiler for the SVP's program |
| `vdp.c`, `vdp_queue.h`, `fast.c`, `bulk.c` | the video chip as the game sees it, with fast paths for common writes |
| `mid.c` | graphics that change while they are being displayed |
| `draw.c`, `rsp_plan.S`, `rsp_cols.S`, `rsp_sprites.S`, `rsp_vdp.S`, `rsp_gather.S`, `rsp_colors.S` | drawing: the CPU passes on the frame. One RSP program after the other copies what changed, prepares columns that scroll separately, makes the display lists, draws the sprites, draws the planes, and makes the palettes and the RDP's command list |
| `sound.c`, `rsp_fm.S`, `fm.h` | sound: register writes become commands, and the RSP microcode synthesises the audio |
| `rcp.c` | starts the RSP programs and the RDP, one after the other |
| `render_ref.c`, `fmref.c` | drawing and FM synthesis in plain C, used as the reference in [tests](../testing.md) |
