---
sidebar_label: Performance
description: Caches, code placement and the other techniques that decide how fast the emulator runs.
---

# Performance

Most of the speed comes from the overall design: recompiling the code of both CPUs, using the TLB for memory accesses, and moving drawing and FM synthesis to the RSP. Beyond that, what matters most is the CPU's cache.

## The CPU mostly waits for memory

In a demanding frame, the CPU spends more than half of its time waiting for memory, slightly more of it for code than for data. The caches are small, at 16 KB for instructions and 8 KB for data, and they are *direct mapped*: each memory address can only be stored in one place in the cache. Two functions that share a place evict each other every time they are called, even if the rest of the cache is empty.

UltraGen64 therefore controls where its code and data end up in the cache.

```mermaid title="How the instruction cache is divided"
flowchart LR
  subgraph M [Memory]
    H[(Functions that run<br/>on every line)]:::mem
    T[(Recompiled code)]:::mem
    R[(Everything else)]:::mem
  end
  subgraph I [Instruction cache, 16 KB]
    A[Start<br/>reserved]:::cpu
    B[Rest]:::cpu
  end
  H --> A
  T --> B
  R --> B
```

- `src/hot.txt` lists the emulator's functions by importance. The linker places them in this order from the start of the cache.
- Recompiled code avoids the part of the cache used by the most important functions. The gaps this leaves in memory are used for code that was found in advance and may never run.
- When frames start to take too long, the emulator samples what the CPU is running and moves the busiest recompiled code together, so that it doesn't evict itself.
- The 68000's registers and the state of the video chip have a fixed place in the data cache. It corresponds to the middle of the 64 KB of work RAM, because games use the start and the end most.

:::warning[Measure more than one game]

Any change can move code around and make a game several percent faster or slower, even if the change has nothing to do with speed. In one case the difference was 40%. A single measurement proves nothing.

:::

## Techniques

| Technique | Described in |
|---|---|
| All 68000 registers are kept in N64 registers | [68000 recompiler](processors/m68k.md) |
| Flags are only computed if they are read | [68000 recompiler](processors/m68k.md) |
| The TLB maps the Genesis addresses | [Memory](architecture/memory.md) |
| Chip accesses cause one exception, then become function calls | [Memory](architecture/memory.md) |
| Idle loops are skipped, including those only found while the game runs | [Timing](architecture/time.md) |
| The Z80's waits, more than half of its time in most games, are recognised and skipped while the game runs | `z_back` in `src/z80_entry.S` |
| Line interrupts that a game has switched off don't stop the 68000. They are counted when the game switches them on again | `md_settle` in `src/lines.c` |
| When the memory for recompiled code is full, the oldest part is emptied a little in each frame | `clear_ahead` in `src/jit.c` |
| Code is found and recompiled before the game starts | [Finding code early](processors/finding-code.md) |
| Loops that fill video memory become one copy | [68000 recompiler](processors/m68k.md) |
| Decoded tile rows are reused in the next frame | [Drawing](video/drawing.md) |
| Colour changes are stored as a list, not as a palette per line | [Video chip](video/vdp.md) |
| Each FM channel has its own vector lane | [Sound](sound.md) |
| RSP code is ordered by a search program | [Drawing](video/drawing.md) |

## Profiling

```bash
tools/prof.sh GAME.bin 600 900
```

This runs the game in a modified version of ares and prints the time spent in each function between two frames, here 600 and 900. It needs the changes in `tools/ares.patch`.
