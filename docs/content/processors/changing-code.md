---
sidebar_label: Self-modifying code
description: How recompiled code stays correct when a game modifies its own program in RAM.
---

# Self-modifying code

Code on a cartridge never changes, but code in RAM can, and many demanding games make use of that. They unpack routines into work RAM, or write new values directly into the instructions of an inner loop. The recompiled version is then out of date.

Checking every write to RAM would slow all of them down. Instead, blocks that were recompiled from RAM check their own source before they run.

```mermaid title="How a block from RAM checks its source"
flowchart TD
  A[Enter the block]:::cpu --> B{Has the source<br/>changed?}:::cpu
  B -->|no| C[Run]:::cpu
  B -->|yes| D{Is there<br/>another version?}:::cpu
  D -->|yes| E[Try that one]:::cpu
  E -->|same check| B
  D -->|no, fewer than four| F[Recompile a new version]:::cpu
  F --> C
  D -->|no, already four| G{What changed?}:::cpu
  G -->|only operands| H[Read operands from RAM<br/>at run time]:::cpu
  G -->|the instructions| I[After eight changes,<br/>use the interpreter]:::cpu
```

- **Several versions** help with games that switch between a few variants of a routine.
- **Operands read at run time** help with games that write a new number into an instruction before each use. The instruction is recompiled once and loads its operand from RAM.
- **The interpreter** is the last resort for code that keeps changing. Recompiling it over and over would cost more than it saves.

The check runs at the start of the block and compares two instruction words at a time. It isn't free, but only code in RAM needs it.

## Bank switching

A cartridge with bank switching can place different code at the same address. If any code was recompiled from the bank that changes, all recompiled code is discarded before the 68000 continues.
