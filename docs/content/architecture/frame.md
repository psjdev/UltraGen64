---
sidebar_label: One frame, start to finish
description: How the three chips share the work of one sixtieth of a second, and what happens when a frame is late.
---

# One frame, start to finish

A Genesis frame has 262 lines, of which usually 224 are shown. The emulator runs a whole frame in one go, as fast as it can, and then waits for the television.

```mermaid title="Who does what during one frame"
sequenceDiagram
  participant C as VR4300
  participant R as RSP
  participant D as RDP
  participant T as TV and speaker
  Note over C: read the controllers
  C->>C: run lines 0 to 223, note each line
  C->>R: picture notes (line 224)
  Note over R: draw planes, sprites, lines
  C->>C: run lines 224 to 261
  R->>D: colour numbers are ready
  C->>R: sound commands (waits its turn)
  Note over D: look up colours
  Note over R: compute the FM samples
  D->>T: finished framebuffer
  R->>T: finished sound buffer
  C->>C: spare time: translate ahead
```

The hand-over at line 224 is the important moment. On a Genesis the vertical blank begins there, and the game starts to prepare the next picture. By then the emulator has noted all that the old one needs, so the RSP can draw it while the 68000 goes on.

## Order within the frame

`md_frame()` in `src/md.c` is short enough to describe completely:

1. Start new notes for the picture.
2. Run the 68000 through the shown lines. It is stopped at each line where the game asked for a line interrupt.
3. Close the notes and bring the Z80 up to the same time.
4. Hand the picture over.
5. Raise the vertical interrupt for both processors. The Z80 sees its one for a single line.
6. Run the rest of the lines, and carry over the clocks that the last instruction took too many.

The Z80 is not run line by line. It falls behind and catches up whenever the two could notice each other. [How time is kept](time.md) explains when that is.

## The RSP does one job at a time

The RSP has room for 4 KB of code, so drawing and sound are two programs that are loaded in turn. An interrupt at the end of each starts the next one, with no help from the main program.

```mermaid title="What the RSP does next"
stateDiagram-v2
  [*] --> Idle
  Idle --> Drawing: picture handed over
  Idle --> Sound: samples ordered
  Drawing --> Sound: done, starts the RDP
  Sound --> Drawing: the next picture waits
  Sound --> Idle: done, buffer joins the ring
  Drawing --> Idle: done, no sound ordered yet
```

## Buffers hide the uneven frames

Some frames cost far more than others. A scene change can take twice the time that there is, although the average is low. Two buffers cover that:

- **Pictures** are shown two television frames after their place in time. A frame that takes a little too long is finished before anybody would see it. There are three framebuffers: one is shown, one is waiting, one is being filled.
- **Sound** waits in a ring of six buffers, and the audio chip holds two more. The playback rate is nudged by less than 1%, too little to hear, to keep the ring from running dry. If it runs dry all the same, the sound crackles.

The price is a fixed delay between button and picture of two frames.

## When a frame is late anyway

```mermaid title="The decision at the end of each frame"
flowchart TD
  A{How far behind<br/>the television?}:::cpu
  A -->|not at all| B[Translate code ahead<br/>until the next picture]:::cpu
  A -->|one frame| C[Go on without waiting]:::cpu
  A -->|two or more| D{Is there sound<br/>in reserve?}:::cpu
  D -->|yes| E[Let time stand still<br/>for one picture]:::cpu
  D -->|no| F[Leave out the drawing<br/>of one picture]:::cpu
```

The game's own logic is never skipped. Leaving out a drawing saves the RSP's work only, and it never happens twice in a row. The [results](../results.md) count both cases as a dropped picture. If the emulator is more than eight frames behind, it stops trying to catch up and starts counting afresh.
