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
| slowdowns | 12 scenes that do what made real games slow on the N64, see [below](#the-slowdown-scenes) |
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

## The slowdown scenes

SLOWDOWNS in the menu opens 12 scenes that aren't part of the tour. Each one does a single thing that made real games drop frames in
UltraGen64, while a Genesis handles it with time to spare. They contain no code, graphics or sound from those games. ALL OF THEM plays them in
a row, four seconds each, and shows a table. A single scene repeats, with the same buttons as the 17 tests.

| Scene | What it does | Average | Highest | Seen in |
|---|---|---|---|---|
| 1 IRQ every line | a horizontal interrupt on every line while the 68000 runs code without loops, so it is interrupted at a different place each time | 109 | 140 | The Lawnmower Man |
| 2 long fill | one long loop writes to video memory from the blank until far into the frame, with line interrupts on but masked | 195 | 221 | Kid Chameleon |
| 3 idle loop | waits for the end of the frame in a loop, with line interrupts on but masked | 25 | 40 | The King of Fighters '98 |
| 4 write per line | waits for each line and writes a colour and two scroll values, most of them unchanged | 226 | 226 | racing games |
| 5 status reads | reads the video chip's status thousands of times a frame | 204 | 214 | Daffy Duck in Hollywood, The Incredible Hulk |
| 6 streaming | sends tile graphics while the frame is being drawn, a few bytes a line | 107 | 207 | Shanghai 3, Thunder Force IV, Chuck Rock |
| 7 unrolled code | hundreds of copy instructions in a row instead of a loop, a different routine every half second | 113 | 126 | Chase H.Q. II, Super H.Q. |
| 8 new scenes | 150 routines that have never run before, every 48 frames | 108 | 130 | HardBall III |
| 9 self-modifying | a line interrupt in RAM that changes its own instructions on every line | 44 | 64 | OutRunners, OutRun, Super Monaco GP, Comix Zone, Contra: Hard Corps |
| 10 Z80 bus | the Z80 is never idle, and the 68000 takes its bus 150 times a frame | 95 | 105 | Crystal's Pony Tale |
| 11 FM busy flag | reads the FM chip's busy flag before every write | 112 | 122 | about two thirds of all games |
| 12 tagged address | an address register holds a flag in its top byte, which the 68000 ignores, from the middle of the scene on | 107 | 118 | F1, HardBall III, Blood Shot |

Average and highest are the last line that the 68000 needed, as in the table above. A Genesis drops no frame in any of them.

With `debug.z64` the table has another column, N64: the frames that the N64 dropped or skipped, plus audio dropouts. It includes the moment when
UltraGen64 recompiles a scene for the first time, because a player would see that too.

What the scenes can't show is bad luck with the N64's caches. A game can lose a few percent only because two of its routines end up in the same
cache lines, and that changes with every version.

The scenes are in `slow.c` and `slow.s`, and `slowcode.py` generates the large amounts of code for scenes 1, 3, 7, 8, 9 and 12. `slowrefs.h` has the
expected results, from the PC build of UltraGen64. Genesis Plus GX computes the same checksums, and so does Nuked-MD
in a short run of 10 frames a scene, with times within 3 lines. Scene 11's times come from Genesis Plus GX: UltraGen64 doesn't emulate the busy flag
yet, finishes sooner than a Genesis, and therefore gets TIME instead of PASS.
`make X="-DAUTO=6"` builds a ROM that starts with these scenes, and `make X="-DAUTO=6 -DCASE=2"` one that plays only scene 2.

## How the pictures are made

`make` draws everything. There are no picture files. Reddy, the enemies, the ship, the boulder and the plane are models made of rounded shapes
(`hero.py`, `cast.py`); `model.py` lights them and turns them into 16 colours with an outline. A new pose is a few angles.
`far.py`, `places.py` and `portrait.py` paint the scenery, and `art.py` cuts all of it into tiles and palettes for the chip.
