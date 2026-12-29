---
sidebar_label: Where the speed comes from
description: Caches, code placement and the other techniques that decide how fast the emulator runs.
---

# Where the speed comes from

Most of the gain comes from the big decisions: translating the programs, letting the TLB find memory, giving drawing and FM to the RSP. After that, one thing decides the rest.

## The processor mostly waits for memory

More than half of the main processor's time in a heavy picture goes into waiting for memory, a little more of it for code than for data. The caches are small, 16 KB for code and 8 KB for data, and they are *direct mapped*. Each address has exactly one place where it can be. Two functions that share a place push each other out on every call, however empty the rest of the cache is.

So the emulator decides itself what goes where.

```mermaid title="How the code cache is divided"
flowchart LR
  subgraph M [Memory]
    H[(Functions that run<br/>on every line)]:::mem
    T[(Translated code)]:::mem
    R[(Everything else)]:::mem
  end
  subgraph I [Code cache, 16 KB]
    A[Start<br/>kept free]:::cpu
    B[Rest]:::cpu
  end
  H --> A
  T --> B
  R --> B
```

- `src/hot.txt` lists the functions in order of importance. The linker puts them in that order at the start of the cache.
- Translated code stays out of the part where the most important ones are. The gaps are used for code that was found ahead of time and may never run.
- When pictures get full, a timer looks where the processor is, and the busiest translated code is moved together, so that no part of it pushes out another.
- The 68000's registers and the video chip's state have a fixed place in the data cache. Games use the start and the end of their 64 KB most, so the middle was chosen.

:::warning[Measure more than one game]

Because of this, an unrelated change can move code and make a game several percent faster or slower. In one case it was up to 40%. A single measurement proves nothing.

:::

## The list of techniques

| Technique | Where |
|---|---|
| All 68000 registers stay in N64 registers | [68000 translator](processors/m68k.md) |
| Flags are computed only if they are read | [68000 translator](processors/m68k.md) |
| The TLB maps the game's own addresses | [Memory](architecture/memory.md) |
| Accesses to chips trap once, then become calls | [Memory](architecture/memory.md) |
| Waiting loops jump to the next event, also ones found while the game runs | [Time](architecture/time.md) |
| Code is found and translated before the game starts | [Finding code](processors/finding-code.md) |
| Fill loops become one copy | [68000 translator](processors/m68k.md) |
| Unpacked tile rows are kept between pictures | [Drawing](video/drawing.md) |
| Colour changes are a list, not a palette per line | [Video chip](video/vdp.md) |
| One vector lane for each FM channel | [Sound](sound.md) |
| RSP code is arranged by a search program | [Drawing](video/drawing.md) |

## Finding out where the time goes

```bash
tools/prof.sh GAME.bin 600 900
```

This plays the game in a modified ares and prints the time of each function between two frames. It needs the changes in `tools/ares.patch`.
