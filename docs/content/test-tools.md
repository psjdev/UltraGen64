---
sidebar_label: GENBENCH60 tools
description: What GENBENCH60 offers besides its tour, from stepping through single frames to stress tests that run for hours.
---

# GENBENCH60 tools

By default, GENBENCH60 plays a tour of 17 test scenes. Pressing START on the title screen opens a menu with a playable level and several tools for finding bugs and measuring performance. They work on the N64, in every Genesis emulator and on a real Genesis.

| Question | Tool |
|---|---|
| What does a scene look like frame by frame? | any of the 17 tests |
| Does it behave like a real Genesis? | self-check |
| Does it still do so after hours? | long run |
| How much load can it handle? | load sliders |
| Can it handle what slowed down real games? | slowdowns |
| Is the sound clean, in tune and in sync with the video? | sound and sync |

## Controls

| Action | Genesis | N64 |
|---|---|---|
| start, pause, resume | START | START |
| advance one frame (hold for slow motion) | B | A |
| restart the test | C | R or C-down |
| back to the menu | A | B |

In the playable level, all three buttons jump and START returns to the menu.

## Repeating a single test

A test chosen from the menu repeats until you stop it. The third line on the screen shows the current loop, the number of the frame that took the 68000 longest, and the result of the last loop:

- `PASS`: everything as on a real Genesis
- `LATE`: the 68000 finished at least one frame too late
- `RESULT`: the test computed something different
- `TIME`: the result is correct, but the test ran faster or slower than on a real Genesis

Line effects stay active while a test is paused, so you can compare the image in detail.

On the N64, a few frames may be skipped in the first loop. The tools have their own copies of the tests, which are only recompiled when you open them, so that the tour can use all of the memory. The overlay of `debug.z64` resets when the second loop starts.

## Self-check

The self-check runs 38 small tests of the hardware. They check, for example, whether the collision of two sprites is detected, how many lines a DMA copy takes, the results and flags of 2,592 calculations, and how fast the Z80 counts. Each test produces a number that has to match the one from Nuked-MD, which simulates the Genesis based on photos of its chips. Speeds may differ by up to 3%.

Press START afterwards to run all 17 test scenes and compare their results in the same way. On the N64, this is the first loop of each test, so `debug.z64` may count a few skipped or repeated frames. On a European console, everything that depends on 60 frames per second shows `50HZ` instead of `PASS` or `FAIL`.

A `FAIL` isn't always something you would notice in a game. It marks a known difference from the real hardware.

## Long run

The long run repeats all checks and tests, in a different order each time. Its purpose is to find errors that only appear after a while, so later rounds are compared with the first one. An error is any result that differs from the first round, or any frame that the 68000 finishes late. With `debug.z64`, dropped frames, skipped frames and audio dropouts on the N64 also count, starting with the second round.

The first error stays on the screen with its round, test and type. It is also stored in the cartridge's save memory, so it survives a crash or a power cycle, and the menu shows it.

## Load sliders

With the load sliders, you can turn up the number and size of sprites, the lines with a horizontal interrupt, the sound channels, the work for the 68000, and the bytes copied by DMA. Press C to raise the selected slider automatically, one step per second, until frames are dropped. The screen then shows the last step that still worked.

With `debug.z64`, this finds the limit of the N64. With `ultragen64.z64`, it can only detect when the emulated 68000 is too slow.

## Slowdowns

12 scenes that aren't part of the tour. Each one does a single thing that made real games drop frames in UltraGen64, such as a horizontal interrupt on every line, self-modifying code, or a loop that reads the video chip's status thousands of times per frame. A real Genesis drops no frames in any of them. The scenes were written from scratch and contain nothing from the games.

`ALL OF THEM` plays the 12 scenes in a row, which takes about 50 seconds, and shows a table with the average and highest line that the 68000 needed, dropped frames, and the result of each scene. `PASS` means the same result and timing as the stored reference. With `debug.z64`, the N64 column counts the frames that the N64 dropped or skipped, plus audio dropouts. You can also choose a single scene, which then repeats like any other test.

[bench/README.md](https://github.com/psjdev/ultragen64/blob/main/bench/README.md#the-slowdown-scenes) lists the scenes and the games they are based on.

## Sound and sync

This tool plays a steady 440 Hz tone (concert A) from the FM chip, the PSG, the sample channel or all three. Dropouts and crackling are easy to hear in a steady tone.

To test synchronisation, the screen flashes and a beep sounds once a second, while a ball crosses the middle of a ruler. If the beep seems early or late, move it with up and down until both match. The number shows the delay in frames and milliseconds.

## Exceptions

If the 68000 hits an exception, a red screen shows its type, the test and frame, the address and all registers. The cause is a bug in the emulator or in the game. A photo of this screen makes a good bug report.
