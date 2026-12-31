---
sidebar_label: Performance overlay
description: A build of UltraGen64 that shows on screen how busy the N64's chips are and what the slowest frames spent their time on.
---

# Performance overlay

`debug.z64` is a separate build of UltraGen64 with a performance overlay. The normal ROM doesn't contain any of it, so it isn't slowed down. The overlay works with every game and is meant for real consoles: one photo of the TV shows how a game performs there.

```bash
make debug.z64
python3 tools/pack.py debug.z64 GAME.bin GAME-debug.z64
```

Press **Z** on controller 1 to switch between the overlay, a table of the slowest frames, and nothing. Hold Z for a second to reset all values.

## The overlay

The overlay is a dark strip in the lower part of the screen. It updates four times a second:

```text title="Example: scene 6 of GENBENCH60"
60HZ  CPU 68K Z80 DRW SND NEW RSP RDP
 1487  59  36   7  13   3   0  35  12
 1359  81  49  10  13   3   5  35  12
MADE 0 FLT 0 INT 225 COL 182    1115K
MADE 4 FLT 0 INT 225 COL 181
DROP 0 LATE 0 SKIP 0 AUDIO 0 BUF 2
```

The white line shows the current load, averaged over 16 frames. The yellow line shows the slowest frame so far, meaning the one that kept the CPU or the RSP busy longest. Both start with the frame number, counted from the start of the game, so you can find the same frame again in an emulator.

The other numbers in these two lines are percentages of the time available for one frame: 1/60 of a second, or 1/50 for European games. The header shows which one applies. A chip that reaches 100 or more is too slow, and its number turns red.

| Column | What it measures |
|---|---|
| `CPU` | total CPU time. The next five columns are parts of it |
| `68K` | the game's 68000 code, including its accesses to the video chip and everything without a column of its own |
| `Z80` | the sound driver |
| `DRW` | preparing the display lists for the RSP and the RDP |
| `SND` | preparing the sound commands |
| `NEW` | recompiling code that hasn't run before |
| `RSP` | drawing and FM sound on the RSP |
| `RDP` | the RDP. ares and gopher64 report almost no time for it; a real console does |

The next two lines show what happened in those frames, again for the current and the slowest one:

| Label | Meaning |
|---|---|
| `MADE` | blocks of code that were recompiled |
| `FLT` | memory accesses that went somewhere unexpected, so that the code had to be patched |
| `INT` | horizontal interrupts |
| `COL` | colours changed during the frame |
| `1115K` | free memory for recompiled code. For two seconds, `FLUSH` appears here when all recompiled code was discarded, and `PACK` when the busiest code was moved together |

The last line counts problems. In GENBENCH60, it is reset for each scene.

| Label | Meaning |
|---|---|
| `DROP` | dropped frames: the previous frame was shown again because the next one wasn't ready |
| `LATE` | frames that were finished late. Two frames are always buffered, so a single late frame isn't visible |
| `SKIP` | skipped frames: not drawn, in order to catch up |
| `AUDIO` | audio dropouts |
| `BUF` | the lowest number of audio buffers waiting, not counting the two in the audio interface. 0 means that a dropout was close |

Below that is a graph of the last 222 frames, with one column per frame. The height shows the CPU time: green below 75%, yellow up to 100%, red above. The thin line marks 100%, and the blue dots show the RSP time. A dark red column is a dropped frame. A magenta or cyan dot at the top marks a flush or a pack.

## The slowest frames

The table has one line for each of the 17 scenes in GENBENCH60. In other games, each line covers ten seconds and the newest line replaces the oldest; its number is green. The line `ALL` covers everything since the start. The columns are the same as in the overlay, except that `DRP` replaces `RDP` and counts the dropped frames in that scene. The RDP time is in the debug output described below.

The overlay and the table are hidden while GENBENCH60 shows its results or one of its tools. Press Z to show them again.

At the end of each scene, or every ten seconds, the same information is written in full to the debug output (ISViewer), which ares and some flash cartridges support:

```text
slowest of part 6: picture 1377, cpu 1156k of 1562k = 68000 812k, Z80 109k, lists 156k, sound 62k, new code 15k; RSP ...
```

## The cost of measuring

The overlay excludes its own CPU time from the values it shows. The RDP draws it in a separate step after the frame is finished, and the CPU prepares it after its own time was measured.

As a percentage of a frame's time, it costs:

| On screen | CPU | RSP | RDP |
|---|---|---|---|
| Overlay | 0.6 | 0 | 1.5 |
| Table | 0.6 | 0 | 3.7 |
| Nothing | 0.4 | 0 | 0 |

Writing to the debug output takes another 4% of one frame at the end of each scene or ten-second period.

When you compare single scenes in `debug.z64` and `ultragen64.z64`, ignore differences of less than about 7%. The emulator samples what the CPU is doing to decide which recompiled code to move together, so the result differs between the two builds, and either one can come out ahead.

The `LINE` and `DROP` values that GENBENCH60 itself shows on screen describe how a real Genesis would do. They say nothing about the N64.
