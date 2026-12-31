---
sidebar_label: Finding code early
description: How the emulator finds and recompiles a game's code before it is needed, to avoid stutter.
---

# Finding code early

Recompiling takes time. If it only happened when code is first needed, the game would stutter at the start of every new scene. UltraGen64 avoids that in two ways: it recompiles as much as possible before the game starts, and it doesn't recompile code that hardly ever runs.

## Before the game starts

Following branches from the start address only finds part of a game's code. Most routines are reached through tables, such as a list of addresses for the different types of enemies, or a list of offsets for the states of a menu. The emulator therefore searches all code it recompiles for signs of such tables, and recompiles what they point to.

```mermaid title="How code is found before the game starts"
flowchart TD
  A[Start address and<br/>interrupt addresses]:::md --> Q[(Addresses to<br/>recompile)]:::mem
  Q --> T[Recompile the block]:::cpu
  T -->|its branches| Q
  T -->|address loads,<br/>jumps through tables| J[(Possible tables)]:::mem
  J --> R{Does the target<br/>look like code?}:::cpu
  R -->|yes| Q
  R -->|no| X[End of the table]:::cpu
  Q -->|nothing left| S[Scan the cartridge for<br/>pointers to routines]:::cpu
  S --> R
```

To check whether something looks like code, the emulator decodes the next 24 instructions. All of them have to be valid, and branches must lead to possible addresses. Data quickly fails this test.

The search takes half a second at most, which is why games start with a short delay.

## While the game runs

When a frame is finished early, the emulator uses the remaining time to recompile more code from the same lists. Code next to something that has already run comes before code that was only guessed at.

## Code that isn't worth recompiling

Recompiling a block takes about as long as interpreting it a hundred times, and the start of a scene is full of code that runs only once. New code is therefore interpreted first, and only recompiled if the game keeps coming back to it.

```mermaid title="How a piece of code progresses"
stateDiagram-v2
  [*] --> Unknown
  Unknown --> Recompiled: found before it runs
  Unknown --> Interpreted: reached by the game
  Interpreted --> Recompiled: third visit
  Recompiled --> Linked: other blocks jump to it directly
  Linked --> Unknown: code memory is full
```

An address in the middle of an existing block has to be reached more often before it gets a block of its own. Usually it was only reached because a time slice happened to end there.

## Unrolled loops with many entry points

Duke Nukem 3D draws its walls with long unrolled loops and enters them at hundreds of different points. A full block for each entry point would fill up the memory. The recompiler therefore remembers where each instruction is inside a block. For a new entry point, it only creates a tiny block that corrects the cycle count and jumps into the middle of the existing one.
