---
sidebar_label: Code that changes itself
description: How translated code stays right when a game rewrites its own program in RAM.
---

# Code that changes itself

Code on a cartridge never changes. Code in RAM can, and many demanding games use that. They unpack routines into the work RAM, or write new numbers straight into the instructions of an inner loop. A translation of such code can be out of date a moment later.

Watching every write to RAM would slow down all of them. Instead, translated code from RAM checks itself.

```mermaid title="A stretch made from RAM checks its source"
flowchart TD
  A[Enter the stretch]:::cpu --> B{Is the source still<br/>what I was made from?}:::cpu
  B -->|yes| C[Run]:::cpu
  B -->|no| D{Another version<br/>known?}:::cpu
  D -->|yes| E[Try that one]:::cpu
  E -->|same question| B
  D -->|no, fewer than four| F[Make one more version]:::cpu
  F --> C
  D -->|no, already four| G{What differs?}:::cpu
  G -->|only operands| H[Read those from RAM<br/>each time]:::cpu
  G -->|the instructions| I[Count it. After eight times,<br/>leave it to the interpreter]:::cpu
```

- **Several versions** suit games that switch between a few variants of a routine.
- **Operands read at run time** suit games that write a new number into an instruction before each use. The instruction is translated once, and only its number is loaded.
- **The interpreter** is the last resort, for places where different code turns up all the time. Translating it again and again would cost more than it gains.

The check compares two instruction words at a time, in the open, at the start of the stretch. It is not free, but it only burdens code that lives in RAM.

## Bank switching

A cartridge with bank switching can put other code at the same address. If anything was translated from the window that changes, everything translated is dropped before the 68000 goes on.
