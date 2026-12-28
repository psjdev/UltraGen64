---
sidebar_label: Finding code early
description: How the emulator finds and translates a game's code before it is needed, to avoid stutter.
---

# Finding code early

Translating takes time. If it happens when code is first needed, every new scene begins with a hiccup. UltraGen64 avoids that in two ways: it translates as much as possible before the game starts, and it does not translate what hardly runs.

## Before the first picture

Where does a game keep its code? Following branches from the start address finds only a part of it. Most routines are reached through tables: a list of addresses for the kinds of enemies, a list of offsets for the states of a menu.

So whatever is translated is also searched for signs of such tables, and what they point to is translated in turn.

```mermaid title="The search for code before the game starts"
flowchart TD
  A[Start address and<br/>interrupt addresses]:::md --> Q[(Places to<br/>translate)]:::mem
  Q --> T[Translate the stretch]:::cpu
  T -->|its branches| Q
  T -->|address loads,<br/>jumps through tables| J[(Possible tables)]:::mem
  J --> R{Does the target<br/>read like code?}:::cpu
  R -->|yes| Q
  R -->|no| X[That table ends here]:::cpu
  Q -->|nothing left| S[Scan the cartridge for<br/>pointers to routines]:::cpu
  S --> R
```

"Reads like code" is a simple test. The next 24 instructions have to be legal, and branches must lead to possible addresses. Data fails it quickly.

This takes three seconds at the most. It is why a game starts a little late.

## While the game runs

When a frame is finished early, the time until the next picture goes into more translation from the same lists. Places next to code that has run come before places that were only guessed at.

## Not everything is worth it

Making a stretch costs about as much as interpreting its instructions a hundred times. The start of a scene is full of code that runs once. So a new place is interpreted first, and only translated when the game comes back.

```mermaid title="The life of a piece of code"
stateDiagram-v2
  [*] --> Unknown
  Unknown --> Translated: found ahead of time
  Unknown --> Interpreted: reached by the game
  Interpreted --> Translated: third visit
  Translated --> Linked: neighbours jump to it directly
  Linked --> Unknown: memory for code is full
```

A place in the middle of a stretch that already exists has to come up more often before it gets one of its own. Usually it was only reached because a slice of time ended there.

## Long rows with many entrances

Duke Nukem 3D draws its walls with long unrolled rows of instructions and enters them at hundreds of different places. A full stretch for each entrance would fill the memory. The translator keeps the place of every instruction inside a stretch. For a new entrance it makes a tiny one that corrects the clock and jumps into the middle of the row.
