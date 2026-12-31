---
sidebar_label: Tools in GENBENCH60
description: What the test game can do beyond its tour, from single pictures to runs for hours.
---

# Tools in GENBENCH60

GENBENCH60 plays a tour of 17 tests by itself. START on its title opens a menu with more: the level to play, and tools to find out what is wrong or how much room is left. They work on the N64, in every Genesis emulator and on a real Genesis.

| Question | Tool |
|---|---|
| What does this test look like, picture by picture? | one of the 17 tests |
| Does the machine behave like a real Genesis? | self-check |
| Does it still, after hours? | long run |
| How much more could it carry? | load sliders |
| Is it fast enough for the things that slowed real games down? | slowdowns |
| Does the sound crackle, is it in tune, does it come with the picture? | sound and sync |

## Buttons

| | Genesis | N64 |
|---|---|---|
| go, stop the picture, go on | START | START |
| one more picture; held, slow motion | B | A |
| begin the test anew | C | R or C-down |
| back to the menu | A | B |

In the level, all three jump, and START goes back to the menu.

## One test again and again

The third line on the screen shows the loop, the number of the picture that took the 68000 longest, and how the last loop came out: PASS, LATE, RESULT (something else was computed) or TIME (computed right, but faster or slower than a real Genesis). A stopped test keeps its line effects, so its picture can be compared at leisure.

On the N64 the first loop may leave out a few pictures: the tools and their copies of the tests are translated only when they are opened, so that the tour has all the room. The meters of `debug.z64` start again with the second loop.

## Self-check

38 small checks ask the chips for something and get a number: whether two sprites that touch are noticed, how many lines a copy takes, what 2,592 sums with their flags add up to, how fast the sound processor counts. The number has to be the one that Nuked-MD gives, which simulates the Genesis from photographs of its chips. Speeds may be 3% off. START then plays all 17 tests and compares their results in the same way. On the N64 that is the first loop of each test, so with `debug.z64` a few pictures may count as left out or repeated there. On a European console with 50 pictures a second, whatever depends on that says 50HZ instead of PASS or FAIL.

FAIL is not always something a game would notice. It is a place where the emulator is known to be different.

## Long run

Checks and tests, round after round, in another order each time. What an emulator always does differently is the self-check's business; here the first round is the measure, and an error is what comes out differently later on, or a picture that the 68000 finishes late in any round. With `debug.z64`, pictures that the N64 leaves out or repeats and gaps in the sound count from the second round on. The first error stays on the screen with its round, test and kind, and is kept in the cartridge's battery memory, so it survives a crash or somebody switching off. The menu shows it.

## Load sliders

Sprites, their size, lines with an interrupt, sound channels, work for the 68000, bytes copied. Each can be turned up by hand. C turns the chosen one up by itself, one step a second, until pictures are lost, and shows the last step that went well. With `debug.z64` the page knows the N64's share, and the limit is the N64's. With `ultragen64.z64` it can only tell when the 68000 of the Genesis is late.

## Slowdowns

12 scenes that aren't part of the tour. Each one does a single thing that made real games drop frames in UltraGen64, such as a horizontal interrupt on every line, self-modifying code, or a loop that reads the video chip's status thousands of times a frame. A real Genesis drops no frames in any of them. The scenes were written from scratch and contain nothing from the games.

`ALL OF THEM` plays the 12 scenes in a row, which takes about 50 seconds, and shows a table with the average and highest line that the 68000 needed, dropped frames, and the result of each scene. `PASS` means the same result and timing as the stored reference. With `debug.z64`, the N64 column counts the frames that the N64 dropped or skipped, plus audio dropouts. You can also choose a single scene, which then repeats like any other test.

[bench/README.md](https://github.com/psjdev/ultragen64/blob/main/bench/README.md#the-slowdown-scenes) lists the scenes and the games they are based on.

## Sound and sync

A steady 440 Hz, the A that an orchestra tunes to, comes from the FM chip, the tone generator, the sample channel, or all three. Gaps and crackles stand out in a steady tone. Once a second the screen flashes and a beep sounds, while a ball crosses the middle of a ruler. If the beep seems early or late, up and down move it, and the number tells by how much, in pictures and milliseconds.

## When the game itself stops

An exception of the 68000 brings up a red page: which one, in which test and picture, at which address, with all registers. It is a fault of the emulator or of the game, and a photo of it is a good report.
