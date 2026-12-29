# How busy the chips are, and what sharing the memory costs

The ares that the other tools use gives the RDP no time at all and lets every chip use the memory as if it were alone. This
folder adds a meter to [a version of ares](https://github.com/wScottSh/ares) that knows both: how long the RDP takes for a
command, and which chip gets the memory (RDRAM) when several want it. It has no recompiler and plays about 17 pictures a
second, so it is for measuring, not for sweeps through hundreds of games.

    tools/meter/build.sh                                    # once, two minutes; into ~/n64-meter, noted in ~/.ultragen64
    tools/meter/meter.sh GAME.bin                           # 300 pictures of a game that plays by itself, from the 1,500th
    tools/meter/meter.sh GAME.bin -f 2000 -n 200 -w /tmp/x  # others; keeps the measurements, and shows them by function
    tools/meter/meter.sh ROM.z64 -f 600                     # any N64 ROM

GENBENCH60, by part (five minutes):

    tools/mk.sh ultragen64.z64 && python3 tools/pack.py ultragen64.z64 bench/bench.bin b.z64
    tools/meter/meter.sh b.z64 -f 0 -n 4900 -w /tmp/b && tools/meter/meter.py parts /tmp/b.on.tsv /tmp/b.off.tsv

`meter.sh` plays the ROM up to the first of the pictures and goes on from there twice: as on a console, and with a memory of
its own for each chip. All times are in percent of a picture, 1,567,040 processor cycles. The time in which UltraGen64 waits for
the next picture doesn't count as work, nor does the code it translates ahead in that time; `meter.sh` knows where that is in the
`ultragen64.z64` and `genprof.z64` built here, not in other ROMs. A game that plays by itself may sit in a menu or a pause:
`-w` keeps the last picture, and `-s` takes a script of buttons (described in `tools/n64-timing/README.md` of the emulator).

What sharing costs is, for the RSP and the RDP, how much longer they are busy than with a memory of their own, since they work on
while they wait. For the processor, which stands still, it is the sum of its waits: the line "together" of `meter.sh`. Refresh is
part of that, 0.1 to 0.8. What `meter.sh` prints as the processor's difference between the two runs is mostly a little more, from
1.5 lower to 4 higher here: the game is at another place then, or translated code lies elsewhere in the caches.

## Results (2026-12-29, main d3b0dec)

In percent of a picture's time. Of each part the first 20 pictures, which build it up, are left out; the RDP is busy for up to
23% in one of those.

| GENBENCH60 | Processor | RSP | RDP, average | RDP, worst | Sharing costs: processor | RSP | RDP |
|---|---|---|---|---|---|---|---|
| 1 processor | 30 | 42 | 9 | 13 | 2.1 | 1.4 | 1.0 |
| 2 copying | 43 | 38 | 9 | 9 | 3.6 | 1.2 | 1.0 |
| 3 80 sprites | 28 | 74 | 9 | 9 | 1.0 | 1.7 | 1.0 |
| 4 line scroll | 29 | 35 | 9 | 9 | 3.0 | 0.8 | 1.1 |
| 5 column scroll | 29 | 50 | 9 | 9 | 1.4 | 1.6 | 1.0 |
| 6 line interrupts, one on every line | 65 | 34 | 12 | 13 | 3.6 | 0.7 | 1.3 |
| 7 shadow and light | 25 | 71 | 9 | 9 | 1.0 | 1.2 | 1.0 |
| 8 game | 37 | 44 | 9 | 10 | 2.6 | 1.6 | 1.0 |
| 9 all at once | 46 | 87 | 9 | 13 | 2.7 | 2.0 | 0.7 |
| 10 3D road | 75 | 43 | 11 | 14 | 3.1 | 1.3 | 1.2 |
| 11 3D hall | 66 | 42 | 9 | 10 | 3.2 | 1.4 | 1.0 |
| 12 tilting | 37 | 75 | 9 | 9 | 1.7 | 3.0 | 1.0 |
| 13 fire and arms | 43 | 53 | 9 | 9 | 1.7 | 1.5 | 1.0 |
| 14 searchlight | 65 | 47 | 10 | 10 | 3.1 | 1.8 | 1.0 |
| 15 chase | 92 | 47 | 10 | 12 | 6.2 | 1.5 | 1.2 |
| 16 rotation | 45 | 56 | 9 | 9 | 3.9 | 2.6 | 0.7 |
| 17 more colours | 26 | 84 | 9 | 9 | 0.9 | 1.0 | 0.7 |

The chase drops 2 of its 260 pictures, and none with a memory for each chip; no other part drops one, and no sound is missing.
(In the version before, 3a79607, the chase takes 1,111k cycles a picture instead of 1,434k, and drops nothing.)

Sixteen demanding games, 830 pictures of each (14 seconds) while a robot presses buttons, from the 2,293rd picture on or later. The
robot's scripts are not in the repository; other buttons give somewhat other numbers. All games play; F1's car stands still half of
the time, and Thunder Force IV pauses twice and ends in a game over.

| Game | Processor | RSP | RDP, average | RDP, worst | Sharing costs: processor | RSP | RDP |
|---|---|---|---|---|---|---|---|
| Adventures of Batman and Robin | 53 | 76 | 9 | 9 | 3.4 | 2.6 | 1.0 |
| Alien Soldier | 68 | 48 | 9 | 14 | 6.1 | 3.3 | 1.1 |
| Comix Zone | 58 | 51 | 9 | 9 | 3.3 | 1.8 | 1.0 |
| Commandos | 50 | 51 | 9 | 10 | 6.3 | 3.2 | 1.2 |
| Contra: Hard Corps | 56 | 57 | 9 | 19 | 4.2 | 2.3 | 0.8 |
| Crystal's Pony Tale | 69 | 41 | 9 | 17 | 5.1 | 1.3 | 1.1 |
| F1 World Championship | 88 | 60 | 8 | 16 | 7.5 | 2.8 | 1.0 |
| Gunstar Heroes | 51 | 50 | 9 | 10 | 5.0 | 1.5 | 1.1 |
| Mortal Kombat 3 | 56 | 68 | 9 | 18 | 3.0 | 1.6 | 0.9 |
| Sonic the Hedgehog 2 | 45 | 45 | 9 | 10 | 3.5 | 1.8 | 1.0 |
| Steel Talons | 59 | 40 | 9 | 18 | 4.1 | 1.4 | 1.0 |
| Thunder Force IV | 44 | 40 | 9 | 10 | 4.5 | 1.5 | 0.9 |
| Toy Story | 57 | 53 | 9 | 19 | 5.9 | 2.2 | 1.1 |
| Undead Line | 56 | 41 | 9 | 18 | 4.8 | 1.2 | 1.1 |
| Vectorman | 62 | 84 | 9 | 10 | 5.3 | 3.0 | 0.8 |
| Virtua Fighter 2 | 85 | 54 | 9 | 18 | 5.1 | 1.8 | 0.8 |

None drops a picture in these 14 seconds. Starts of scenes, where the main README reports some, are not among them.

- **The RDP is no bottleneck.** Its work is nearly the same in every game: a copy of the whole picture, twice through the memory
  (a little less in F1, whose picture is narrower). It was never busy when its next list came. Where the
  worst picture shows 14% or more in a game, the work of two fell into one.
- **What sharing costs the processor** in the games goes to the RSP's transfers (1 to 3% of a picture), the video output (1 to 3%),
  refresh and the RDP (up to 1% each).
- **The RSP's transfers** wait for the processor most, 1 to 3% of a picture in the games, and for the video output, 1%.
- **Against the official ares** GENBENCH60's own count of the processor's time is lower here in every part, by 7 to 9% in the
  chase and by 12 to 22% in the others, although sharing costs nothing there. The reason is below, under "The processor". There
  the same version repeats about 125 of the chase's pictures and leaves out about 110. (The main README's table is from an earlier
  version, in which the chase drops nothing.)

## The variables

The emulator writes nothing of this to its output, which has the ROM's own lines only.

| Variable | |
|---|---|
| `N64_METER=FILE` | a line of numbers per picture: why the processor stood still, who held the memory while the processor, the RSP and the RDP waited, how long each chip used it, the RDP's time by kind of work, lists that came while the RDP was still busy (a list begins with a write to `DPC_START`; what is added by `DPC_END` alone belongs to it), changes of the open row by bank. The ROM's own lines stand between them, marked `#` |
| `N64_METER_PICTURE=1` | a picture ends where the ROM prints character 3, as `genprof.z64` does for each of the game's, not with the TV's |
| `N64_PROF=FILE` | processor cycles by address; `FILE.m`: cache misses for code and data; `FILE.lost`: cycles lost to other chips, and all cycles stood still |
| `N64_PROF_FROM`, `N64_PROF_TO` | the pictures to profile between; without them the whole run. `TO` ends it. The characters 1 and 2, when the ROM prints them, start the profile anew and end it |
| `N64_IDLE=FROM-TO,...` | code addresses (hex) of waiting loops; `FROM-TO+` is a function together with what it calls. Their time and stalls are counted in `cpu_idle`, `cpu_idle_stall` and `cpu_idle_lost`, and not in `cpu_stall_*`, `cpu_by_*` and `cpu_own`. Their instructions and their use of the memory are in the other columns |
| `N64_SHARING=off` | a memory of its own for each chip, without waits for refresh |
| `N64_RDP=fork` | the RDP's times as the emulator had them before, see below |

## How far to trust it

It is a model, not a console. Nothing here was compared with UltraGen64 on a real N64.

- **The RDP.** In [100 cases measured on a console](https://github.com/Thar0/rdp-timing-tests) it is off by 5% on average and
  by 15% at worst; the model was set with 60 of them, and the other 40 are off by 6%. These cases draw in 1-cycle and 2-cycle
  mode only. UltraGen64 copies its picture. For copying, filling and loading pixels the emulator's author had no measurements:
  copying took 1.4 times as long as on the console, loading up to 1.7 times, and filling half as long. The meter sets these from
  [a console's log](https://github.com/Nekokabu/N64Research) (`Timing::Meter::RdpCosts`), whose 1-cycle rectangles agree with
  the 100 cases. `rdptest.c` compares with that log, with the picture's output off, for which they were set, and on:

  | | off | on |
  |---|---|---|
  | copying or filling 320x240 or 128x128 | 1% too fast at most | 1% too fast to 3% too slow |
  | copying or filling single lines | 1 to 6% too fast | up to 5% too slow |
  | loading blocks | up to 3% too slow | 4% too slow |
  | loading 256 colours, 16 colours | right, 15% too fast | 2% too slow, 14% too fast |
  | loading or drawing small tiles | 7 to 50% too fast | 6 to 48% too fast |

  UltraGen64 loads tiles as wide as the picture. The log has none; their time is reckoned from the narrower ones.
- **The memory.** What a transfer costs is from the memory chip's data sheet, except 4.5 of the RCP's clocks on top of every read
  by the processor, the RSP and the slower devices, which were set from one measurement of the RSP. Who comes next is an
  assumption, because nothing is published: refresh first, then the video output, then whoever asked first. In the console's log,
  turning the picture's output on makes copying take 2 to 7% longer and filling 2 to 7%; here it is 6 to 10% and 7 to 11%. So the
  meter overstates what the video output costs the RDP. For the processor and the RSP there is nothing to compare with.
- **The processor.** Reads from the cache, from memory and past the cache cost what test programs report for consoles. The time to
  fetch code is from the chip's manual, and no measurement confirms it. That changed lines are written back in the background is
  from the manual too; how fast was set from published times for clearing memory. The official ares lets the processor wait for
  the writing and takes two cycles instead of one for each load and store, so it shows UltraGen64's processor busier than this one
  does.
- **Waits.** A chip's waits are added up while it wants the memory. The RSP goes on with its work meanwhile, so take the
  difference of its busy time between both runs for what sharing costs it.

To compare again after a change here:

    tools/mk.sh rdptest.z64 && ~/n64-meter/build/rundir/bin/n64-run rdptest.z64 --emulated-seconds 6
