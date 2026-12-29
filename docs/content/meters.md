---
description: A build of UltraGen64 that shows on the TV how busy the N64's chips are and what the slowest pictures spent their time on.
---

# Meters on the screen

`debug.z64` is UltraGen64 with meters. It is a ROM of its own, so the normal one carries none of this and is as fast as before. It works with every game, and it is meant for a real console: one photo of the TV tells how a game runs there.

```bash
make debug.z64
python3 tools/pack.py debug.z64 GAME.bin GAME-debug.z64
```

The **Z** button of controller 1 goes from the meters to a table of the slowest pictures, to nothing, and back. Holding it for a second sets everything to zero.

## The meters

A dark strip in the lower part of the picture, four times a second with new numbers:

```text title="Part 6 of the test game, for example"
60HZ  CPU 68K Z80 DRW SND NEW RSP RDP
 1503  68  49   7   8   4   0  34  12
 1377  74  52   7  10   4   1  41  13
MADE 0 FLT 0 INT 224 COL 224    1290K
MADE 1 FLT 0 INT 224 COL 224
REP 0 LATE 0 OUT 0 GAP 0 STORE 2
```

The white line is now, an average over 16 pictures. The yellow one is the slowest picture so far: the one that kept the processor or the RSP busy longest. Both start with the picture's number, counted from the start of the game, so that the same picture can be found again in an emulator.

All other numbers in these two lines are percent of the time that the game has for a picture, a 60th of a second, or a 50th for European games. The first line says which. A chip that needs 100 or more is late; such numbers are red.

| | Whose time it is |
|---|---|
| `CPU` | the N64's processor, everything together. The next five are parts of it |
| `68K` | the game's 68000, with its accesses to the video chip and everything that has no column of its own |
| `Z80` | the sound program |
| `DRW` | the lists that tell the RSP and the RDP what to draw |
| `SND` | the lists for the sound |
| `NEW` | translating code that hasn't run before |
| `RSP` | the vector processor, drawing and FM sound |
| `RDP` | the graphics chip. ares and gopher64 give it hardly any time, a console does |

The next two lines say what was in those pictures, again now and in the slowest one:

| | |
|---|---|
| `MADE` | pieces of code that were translated |
| `FLT` | accesses that turned out to go somewhere else than expected, so that code had to be changed |
| `INT` | line interrupts |
| `COL` | colours that changed in the middle of the picture |
| `1290K` | memory left for translated code. For two seconds it says `FLUSH` when all translated code was thrown away, and `PACK` when the busiest of it moved together |

The last line counts what went wrong. In the test game it starts again with each part.

| | |
|---|---|
| `REP` | pictures that the TV showed twice because the next one wasn't ready |
| `LATE` | pictures that were finished after their time. Two are always in store, so one late picture isn't seen |
| `OUT` | pictures that were left out to catch up |
| `GAP` | gaps in the sound |
| `STORE` | the fewest pieces of sound that were in store, besides the two that the sound chip has. 0 is close to a gap |

Below is a graph with one column for each picture, the last 222 of them. A column is the processor's time: green below 75%, yellow up to 100%, red above; the thin line is 100%. The blue dots are the RSP's time. A dark red column is a picture that was shown twice, a magenta or cyan dot at the top a flush or a pack.

## The slowest pictures

The table has a line for each of the 17 parts of the test game. With other games a line is ten seconds, the newest in the place of the oldest; its number is green. The line `ALL` is everything since the start. The columns are those of the meters. The last one, `REP`, counts the pictures shown twice in that part.

The same lines, with all details, go to the debug output that ares and some flash cartridges have (ISViewer), whenever a part or ten seconds are over:

```text
slowest of part 6: picture 1377, cpu 1156k of 1562k = 68000 812k, Z80 109k, lists 156k, sound 62k, new code 15k; RSP ...
```

## What the meters cost

The times shown are without the meters. The RDP draws them with a list of its own once it is done with a picture, and what the processor does for them comes after its time was taken.

Percent of a picture's time, from a model of the console's chips with a few parts of the test game:

| On the screen | Processor | RSP | RDP |
|---|---|---|---|
| Meters | 0.6 to 0.9 | 0 | 1.5 |
| Table | 0.5 to 0.8 | 0 | 3.7 |
| Nothing | 0.3 to 0.6 | 0 | 0 |

The line for the debug output takes another 4% of one picture, at the end of a part or of ten seconds. A game that just makes its time with `ultragen64.z64` can therefore miss a picture now and then with `debug.z64`.

The tests of the game's own speed on the screen (`LINE` and `LOST` in GENBENCH60) say how a Genesis would do. They know nothing of the N64.
