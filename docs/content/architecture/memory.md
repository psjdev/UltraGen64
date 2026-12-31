---
sidebar_label: Memory
description: How the N64's memory management unit maps Genesis addresses, and how large cartridges fit into 8 MB.
---

# Memory

With the Expansion Pak, the N64 has 8 MB of memory. A Genesis cartridge can take up half of that, and recompiled code is several times larger than the original. This page explains how both fit, and how the emulator avoids an address lookup on every memory access.

## Mapping Genesis addresses with the TLB

Emulators commonly call a function for every memory access to find out what is at the address. UltraGen64 uses the N64's memory management unit (the TLB) instead. It maps the cartridge and work RAM to the same addresses that the 68000 uses, so most accesses are a single N64 load or store.

```mermaid title="What happens to a memory access"
flowchart LR
  A[Load or store in<br/>recompiled code]:::cpu --> B{Address in<br/>the TLB?}:::cpu
  B -->|cartridge or RAM| C[(Direct access)]:::mem
  B -->|no| D[Exception]:::cpu
  D --> E{What is at<br/>this address?}:::cpu
  E -->|a mirror of the RAM<br/>or cartridge| F[Add it to the TLB<br/>and retry]:::cpu
  E -->|a chip| G[Replace the instruction<br/>with a function call]:::cpu
  G --> H[Video, sound,<br/>controllers]:::md
```

An instruction that accesses a chip once will almost always do so again. The first time, it causes an exception, which is slow. The emulator then replaces the instruction with a jump to a small piece of code that calls the right function, so it never causes an exception again.

| Genesis address | Contents | How it is accessed |
|---|---|---|
| `000000`–`3FFFFF` | cartridge, in eight banks of 512 KB | TLB, read only |
| `A00000`–`A0FFFF` | Z80 memory and the sound chips | function call |
| `A10000`–`A1FFFF` | controllers, bus control, bank switching | function call |
| `C00000`–`C0001F` | video chip | function call, with fast paths for common writes |
| `E00000`–`FFFFFF` | 64 KB of work RAM, mirrored | TLB |

Bank switching is almost free this way: changing a bank only changes one TLB entry.

## Memory usage

| Contents | Size |
|---|---:|
| cartridge | up to 2 MB, or a 1.25 MB page cache for larger ones |
| work RAM, video memory, battery-backed save RAM | 64 KB each |
| decoded tile rows for drawing | 928 KB |
| three framebuffers | 450 KB |
| two frames of colour indices | 150 KB |
| recompiled Z80 code | 192 KB |
| recompiled 68000 code and its tables | everything else |

The size of the last entry matters for speed. This memory is used in up to nine parts. When all of them are full, the oldest part is cleared. The code in it that has run is recompiled in the time that is left over in the next frames, so the game rarely has to wait for it.

## Large cartridges

A 4 MB game would leave too little room for its recompiled code. Cartridges larger than 2 MB are therefore not copied into memory as a whole. They are divided into 4 KB pages, and each page is loaded when the game first accesses it.

```mermaid title="Loading a page of a large cartridge"
sequenceDiagram
  participant P as Program
  participant T as TLB
  participant H as Handler
  participant R as Cartridge
  P->>T: read an address
  T-->>P: mapped, returns the data
  P->>T: read another address
  T->>H: not mapped
  alt the page is in memory
    H->>T: map it (a few instructions)
  else it isn't
    H->>H: evict a page not used recently
    H->>R: copy 4 KB
    R-->>H: done
    H->>T: map it
  end
  T-->>P: returns the data
```

This is demand paging, as in a desktop operating system, including the "second chance" replacement rule: a page that was accessed since the last check is kept for another round.

The N64's data cache adds one restriction. It is 8 KB in size and selects a cache line using address bits 4 to 12. Bit 12 of a page's address must therefore stay the same, or the same byte could be in the cache twice. For that reason, even pages are only loaded into even slots, and odd pages into odd ones.
