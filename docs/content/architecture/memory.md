---
sidebar_label: Memory
description: How the Genesis' addresses are mapped with the N64's own hardware, and how large cartridges fit into 8 MB.
---

# Memory

An N64 with the Expansion Pak has 8 MB. A Genesis cartridge can take half of that, and translated code is several times larger than the original. This page is about making both fit, and about reading the game's memory without looking anything up.

## The N64's hardware knows the Genesis' addresses

A normal emulator calls a function for every memory access, to find out what lies at the address. UltraGen64 lets the N64's memory management unit (the TLB) do it. The cartridge and the work RAM appear at the addresses where the 68000 expects them, so most accesses become a single N64 load or store.

```mermaid title="What happens to a memory access"
flowchart LR
  A[Load or store in<br/>translated code]:::cpu --> B{Address known<br/>to the TLB?}:::cpu
  B -->|cartridge or RAM| C[(The byte itself)]:::mem
  B -->|no| D[Exception]:::cpu
  D --> E{What lies there?}:::cpu
  E -->|a mirror of the RAM<br/>or cartridge| F[Add it to the TLB,<br/>try again]:::cpu
  E -->|a chip| G[Rewrite this place<br/>as a call]:::cpu
  G --> H[Video chip, sound,<br/>controllers]:::md
```

The last step is the interesting one. An instruction that touches a chip once will nearly always do so again. The first time, it traps, which is slow. Then the instruction is replaced by a jump to a small piece of code that calls the right function, and it never traps again.

| Genesis address | What it is | How it is reached |
|---|---|---|
| `000000`–`3FFFFF` | cartridge, in eight windows of 512 KB | TLB, read only |
| `A00000`–`A0FFFF` | the Z80's memory and the sound chips | call |
| `A10000`–`A1FFFF` | controllers, bus control, bank switching | call |
| `C00000`–`C0001F` | video chip | call, with short cuts for common writes |
| `E00000`–`FFFFFF` | 64 KB of work RAM, repeated | TLB |

Bank switching comes almost for free: a cartridge that swaps one of its windows changes one TLB entry.

## What lies in the 8 MB

| What | Size |
|---|---:|
| the game's cartridge | up to 2 MB, or a pool of 1.25 MB for larger ones |
| work RAM, video memory, battery memory | 64 KB each |
| unpacked tile rows for drawing | 928 KB |
| three framebuffers | 450 KB |
| two pictures of colour numbers | 150 KB |
| translated Z80 code | 192 KB |
| translated 68000 code and its bookkeeping | all that is left |

The last line is why memory matters for speed. When the space for translated code is full, all of it is thrown away and made again, and that shows as a stutter.

## Large cartridges stay where they are

A 4 MB game would leave too little room for its own translation. So cartridges above 2 MB are not copied. They are cut into pieces of 4 KB, and a piece is fetched when the game first touches it.

```mermaid title="Fetching a piece of a large cartridge"
sequenceDiagram
  participant P as Program
  participant T as TLB
  participant H as Handler
  participant R as Cartridge
  P->>T: read an address
  T-->>P: known, here is the byte
  P->>T: read another address
  T->>H: not known
  alt the piece is in the pool
    H->>T: enter it, a few instructions
  else it isn't
    H->>H: free the place of a piece not used lately
    H->>R: copy 4 KB
    R-->>H: done
    H->>T: enter it
  end
  T-->>P: here is the byte
```

This is the virtual memory of a desktop system on a small scale, down to the replacement rule: a piece that has been read since the last look gets a second chance.

One detail comes from the hardware. The N64's data cache holds 8 KB and picks its line by address bits 4 to 12. A 4 KB piece must therefore keep its bit 12, or the same byte could sit in the cache twice. Even pieces only go to even places, and odd ones to odd places.
