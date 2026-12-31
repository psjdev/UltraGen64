---
sidebar_label: One frame, start to finish
description: How the CPU, RSP and RDP share the work of one frame, and what happens when a frame is late.
---

# One frame, start to finish

A Genesis frame has 262 lines, of which 224 are usually visible. The emulator runs a whole frame as fast as it can, then waits for the display.

```mermaid title="Who does what during one frame"
sequenceDiagram
  participant C as VR4300
  participant R as RSP
  participant D as RDP
  participant T as TV and speaker
  Note over C: read the controllers
  C->>C: run lines 0 to 223, record VDP state
  C->>R: VDP state of all lines (line 224)
  Note over R: draw planes, sprites, lines
  C->>C: run lines 224 to 261
  R->>D: colour indices are ready
  C->>R: sound commands (queued)
  Note over D: apply colours
  Note over R: synthesise FM sound
  D->>T: finished framebuffer
  R->>T: finished sound buffer
  C->>C: spare time: recompile more code
```

The key moment is line 224, where the vertical blank starts. From here on the game prepares its next frame. By then the emulator has recorded everything needed to draw the current one, so the RSP can start drawing while the 68000 continues.

## Order of events

`md_frame()` in `src/md.c` runs through these steps:

1. Start a new record of the video chip's state.
2. Run the 68000 through the visible lines, stopping at each line where the game requested a horizontal interrupt.
3. Finish the record and bring the Z80 up to the same point in time.
4. Submit the frame to the RSP.
5. Raise the vertical interrupt on both CPUs. The Z80 sees it for one line only.
6. Run the remaining lines. If the last instruction ran past the end of the frame, its extra cycles are subtracted from the next one.

The Z80 doesn't run line by line. It is allowed to fall behind, and catches up whenever the difference could matter. [Timing](time.md) explains when that is.

## RSP tasks

The RSP has only 4 KB of instruction memory, so drawing and sound are separate programs that are loaded in turn. When one finishes, an interrupt starts the next one without involving the main program.

```mermaid title="How RSP tasks are scheduled"
stateDiagram-v2
  [*] --> Idle
  Idle --> Drawing: frame submitted
  Idle --> Sound: audio submitted
  Drawing --> Sound: done, starts the RDP
  Sound --> Drawing: a frame is waiting
  Sound --> Idle: done, buffer queued
  Drawing --> Idle: done, no audio waiting
```

## Buffering

Some frames take much longer than others. A scene change can need twice the available time, even when the average load is low. Buffers absorb these spikes:

- **Video:** each frame is displayed two screen refreshes after its actual time, so a frame that takes a little too long is still ready when it is needed. There are three framebuffers: one on screen, one waiting, and one being drawn.
- **Audio:** finished audio waits in a ring of six buffers, and the audio interface holds two more. To keep the ring filled, the number of samples per frame is adjusted by less than 1%, which is inaudible. When frames take too long and the ring runs empty, each frame gets up to 15% more samples (2% in European games, whose frames are nearly as long as the buffers allow). The music then slows down together with the game and keeps its pitch; only samples get lower. If the ring runs empty anyway, you hear an audio dropout.

The cost is two frames of input lag.

## When a frame is late

```mermaid title="What happens at the end of each frame"
flowchart TD
  A{How far behind<br/>the display?}:::cpu
  A -->|not at all| B[Recompile more code<br/>until the next frame]:::cpu
  A -->|one frame| C[Start the next frame<br/>without waiting]:::cpu
  A -->|two or more| D{Are two frames of<br/>audio queued?}:::cpu
  D -->|yes| E[Pause the game<br/>for one frame]:::cpu
  D -->|no| F[Run on at full speed,<br/>skip drawing if all<br/>framebuffers are waiting]:::cpu
```

The game's own logic is never skipped. Running on at full speed refills the audio ring, because every frame that takes less than its time leaves some over. A frame is only left out when the display hasn't shown the earlier ones yet, so each skipped frame wins back the time of a whole one. In both cases the previous frame stays on screen for longer, which the [results](../results.md) count as dropped frames. If the emulator falls more than eight frames behind, it stops trying to catch up and resets its schedule.
