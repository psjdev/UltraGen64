# GENBENCH60

A speed and picture test for the Genesis, and a small platform game with Reddy the red panda. It runs by itself: a tour of
17 parts of four seconds each, eight for the game, then a page of results. START on the title or on the results opens a menu with
the level to play and with tools to look for faults and for room (below).

The target is 60 pictures a second in every part. The page shows, for each part, the last line of the picture that was
still needed for the work (average and highest; a picture has 262 lines) and how many pictures came too late. A real Genesis loses none.

| Part | What it asks for | Average | Highest |
|---|---|---|---|
| 1 processor | sums, turned points, sorting: as many rounds as fit | 251 | 260 |
| 2 copying | as much as fits into the blank, and a hero of 128 x 128 | 162 | 218 |
| 3 80 sprites | more than the chip can show on some lines | 82 | 88 |
| 4 line scroll | both planes, every line | 81 | 87 |
| 5 column scroll | every column | 7 | 8 |
| 6 line interrupts | a colour and a scroll value on every line | 85 | 98 |
| 7 shadow and light | see-through stripes and lamps | 8 | 13 |
| 8 game | the level, played from a script | 102 | 143 |
| 9 all at once | all of the above in one scene | 116 | 122 |
| 10 3D road | hills and curves: an interrupt picks the row of the road for every line, line scroll bends it | 181 | 218 |
| 11 3D hall | floor and ceiling in perspective, by interrupts and line scroll, with pillars in front | 173 | 198 |
| 12 tilting | a ship tilted by line and column scroll together, the hero walks its deck | 89 | 98 |
| 13 fire and arms | two arms of ten balls each in 3D, in front of fire | 205 | 230 |
| 14 searchlight | a beam drawn by the processor, dot by dot, and sent whole in every picture | 196 | 246 |
| 15 chase | towards the eye; the floor is a still picture and all that moves is 15 new colours on every line | 80 | 89 |
| 16 rotation | the whole ground turns: its map is made anew in every picture, 1,120 places | 176 | 250 |
| 17 more colours | a layer of light and shadow sprites on a still picture: 129 colours at once, the palette has 64 | 24 | 31 |

Parts 1 to 9 ask for the same work in every version, so their numbers can be compared. (Part 8 needs 4 lines more since
Reddy runs 3 dots a picture instead of 2.5, so that the ground and the layers behind it move in even steps.) Parts 10 to 17 came with the second.

The first 120 bytes of the work RAM hold the part, the picture's number and the results of parts 1 to 9, the next 96 those of
10 to 17 (`out` in `main.c`). `make X="-DONLY=16"` builds a game that shows one part again and again.

## The tools

| In the menu | What it does |
|---|---|
| the 17 tests | plays one again and again. START stops the picture and goes on, B shows one more picture (held: slow motion), C begins anew, A goes back. The third line shows the loop, the picture that took longest, and whether the last loop came out as on a real Genesis |
| self-check | 38 small checks of the chips: sprite marks, counters, interrupts, copies, video memory, the 68000's sums and flags, exceptions, the sound side. Each gives a number and PASS or FAIL, or 50HZ where a European console has to be different. START goes on with the 17 tests and a table |
| long run | checks and tests round after round, from the second round on in another order each time, for as long as it is left on. The first round is the measure: an error is what comes out differently later on, or a picture that is late in any round. The first one stays on the screen and in battery memory: round, test and kind |
| load sliders | sprites and their size, lines with an interrupt, sound channels, processor work and copying, one by one or together. C turns the chosen one up by itself until pictures are lost, and shows the limit |
| sound and sync | a steady 440 Hz from the FM chip, the tone generator or the sample channel, so that crackles, wobble and a wrong pitch stand out; once a second a flash with a beep. Moving the beep until both seem to come at once measures a delay |

On the N64, B is the A of the Genesis, A the B, and R or C-down the C. With `debug.z64` GENBENCH60 also sees the N64's own load: the
sliders then stop when the N64 leaves out pictures, the long run notes pictures and sounds that came too late (from its
second round on), and the pages name the N64's buttons. With `ultragen64.z64`, and on a Genesis, they only see the 68000 being late.

If the 68000 stops with an exception, in the tour or in a tool, a red page names it, with the test, the picture, the address and the registers.

The right numbers of the checks are in `wanted.h`. They come from Nuked-MD, which is made from photos of the chips, not from a
console on a desk. Three speeds of the 68000 and the Z80's may be 3% off, lines and timers by about one step. Two numbers have another source:
SHIFTS goes by Motorola's manual (a rotation through X by 0 copies X into C, and Nuked-MD clears C), and Nuked-MD ran without battery memory.
`refs.h` has the 17 tests' results. A run of all of them would take Nuked-MD six hours, so they are those of the PC build, and Genesis Plus GX
comes to the same ones, but for up to 6 lines in time. For test 3 it was Nuked-MD that settled the score. A FAIL means: not as there.

`make X=-DAUTO=1` builds a game that goes straight to an entry of the menu, counted from 0, which is how the slow Nuked-MD gets there.

The tools are a second program in the other half of the cartridge, with a copy of the tests of its own. The tour doesn't change by them: its
pictures, sounds and times are what they were, and its code is the same at the same addresses, since the speed on the N64 depends on places.
UltraGen64, which translates a game before it starts, doesn't find the tools until they are opened (`HIDDEN` in the `Makefile`).
A test from the menu needs up to two lines more or less than in the tour.

## How the pictures are made

`make` draws everything. There are no picture files. Reddy, the enemies, the ship, the boulder and the plane are models made of rounded shapes
(`hero.py`, `cast.py`); `model.py` lights them and turns them into 16 colours with an outline. A new pose is a few angles.
`far.py`, `places.py` and `portrait.py` paint the scenery, and `art.py` cuts all of it into tiles and palettes for the chip.
