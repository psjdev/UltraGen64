# GENBENCH60

GENBENCH60 is a benchmark for the Genesis, with a small platform game starring Reddy the red panda. It runs by itself: a tour of 17 test
scenes of four seconds each (eight for the game), followed by a page of results. Pressing START on the title or results screen opens a menu
with the playable level and the tools described below.

The goal is 60 frames per second in every scene. For each scene, the results show the last screen line at which the 68000 was still working
on the frame (average and highest; a frame has 262 lines) and how many frames were finished too late. On a real Genesis, none are.

| Scene | What it tests | Average | Highest |
|---|---|---|---|
| 1 processor | arithmetic, rotated points and sorting, as many rounds as fit | 251 | 260 |
| 2 copying | as much DMA as fits into the vertical blank, and a 128 x 128 character | 162 | 218 |
| 3 80 sprites | more than the VDP can show on some lines | 82 | 88 |
| 4 line scroll | both planes scrolled on every line | 81 | 87 |
| 5 column scroll | both planes scrolled in every column | 7 | 8 |
| 6 line interrupts | a new colour and scroll value on every line | 85 | 98 |
| 7 shadow and light | transparent stripes and lamps | 8 | 13 |
| 8 game | the level, played by a script | 102 | 143 |
| 9 all at once | all of the above in one scene | 116 | 122 |
| 10 3D road | hills and curves: an interrupt selects the row of the road for every line, and line scrolling bends it | 181 | 218 |
| 11 3D hall | floor and ceiling in perspective, using interrupts and line scrolling, with pillars in front | 173 | 198 |
| 12 tilting | a ship tilted with line and column scrolling, while the character walks on its deck | 89 | 98 |
| 13 fire and arms | two 3D arms of ten balls each in front of fire | 205 | 230 |
| 14 searchlight | a beam drawn pixel by pixel by the 68000 and uploaded in full every frame | 196 | 246 |
| 15 chase | towards the viewer; the floor is a still image, animated only by 15 new colours on every line | 80 | 89 |
| 16 rotation | the whole ground rotates: its tile map, 1,120 entries, is rebuilt every frame | 176 | 250 |
| 17 more colours | shadow and highlight sprites over a still image: 129 colours at once from a palette of 64 | 24 | 31 |

Scenes 1 to 9 have the same workload in every version, so their results can be compared. The one exception is scene 8, which needs 4 more
lines since Reddy runs 3 pixels per frame instead of 2.5. That lets the ground and the background layers move in even steps. Scenes 10 to 17
were added in the second version.

The first 120 bytes of work RAM hold the current scene, the frame number and the results of scenes 1 to 9. The next 96 bytes hold the results
of scenes 10 to 17 (`out` in `main.c`). `make X="-DONLY=16"` builds a ROM that repeats a single scene.

## The tools

| Menu entry | What it does |
|---|---|
| the 17 tests | Repeats one test. START pauses and resumes, B advances one frame (hold for slow motion), C restarts, A returns to the menu. The third line shows the loop, the slowest frame, and whether the last loop matched a real Genesis |
| self-check | Runs 38 small hardware tests: sprite flags, counters, interrupts, DMA, video memory, 68000 arithmetic and flags, exceptions, and the sound hardware. Each shows a number and PASS or FAIL, or 50HZ where a European console is expected to differ. START continues with the 17 tests and a table of results |
| long run | Repeats all checks and tests until stopped, in a different order from the second round on. Later rounds are compared with the first: an error is a result that changes, or a late frame in any round. The first error, with its round, test and type, stays on the screen and is stored in save memory |
| load sliders | Changes the number and size of sprites, lines with a horizontal interrupt, sound channels, CPU work and DMA, separately or together. C raises the selected one until frames are dropped and shows the limit |
| slowdowns | Runs 12 scenes that do what made real games slow on the N64, see [below](#the-slowdown-scenes) |
| sound and sync | Plays a steady 440 Hz tone from the FM chip, the PSG or the sample channel, which makes crackling, wobble and wrong pitch easy to hear. Once a second there is a flash and a beep. Moving the beep until both seem simultaneous measures the audio delay |

On the N64, B is the Genesis' A, A is B, and R or C-down is C. With `debug.z64`, GENBENCH60 can also see the N64's own load. The sliders then
stop when the N64 skips frames, the long run reports late video and audio (from its second round on), and the screens show the N64's button
names. With `ultragen64.z64`, and on a Genesis, they can only detect when the 68000 is late.

If the 68000 hits an exception, a red screen shows its type, the test, the frame, the address and the registers.

### Reference values

The expected results of the self-check are in `wanted.h`. They come from Nuked-MD, which is based on photos of the chips, and not from a real
console. Three of the 68000's speeds and the Z80's may differ by 3%, and lines and timers by about one step. Two values have a different
source:

- SHIFTS follows Motorola's manual. A rotate through X by 0 copies X into C, while Nuked-MD clears C.
- Nuked-MD was run without save memory.

The results of the 17 tests are in `refs.h`. Running all of them in Nuked-MD would take six hours, so they come from the PC build of
UltraGen64. Genesis Plus GX gives the same results, apart from timing differences of up to 6 lines. For test 3, Nuked-MD was used to decide
which value is right. A FAIL means that a result differs from these references.

`make X=-DAUTO=1` builds a ROM that opens a menu entry directly, counted from 0. It is used to run the tools in Nuked-MD, which is very slow.

### How the tools are stored

The tools are a separate program in the other half of the cartridge, with their own copy of the tests. They don't affect the tour: its frames,
sound and timing are unchanged, and its code is at the same addresses. That matters because speed on the N64 depends on where code is located.
UltraGen64 recompiles games before they start, but doesn't find the tools until they are opened (`HIDDEN` in the `Makefile`). A test started
from the menu can need up to two lines more or less than in the tour.

## The slowdown scenes

SLOWDOWNS in the menu opens 12 scenes that aren't part of the tour. Each one does a single thing that made real games drop frames in
UltraGen64, while a Genesis handles it with time to spare. They contain no code, graphics or sound from those games. ALL OF THEM plays them in
a row, four seconds each, and shows a table. A single scene repeats, with the same buttons as the 17 tests.

| Scene | What it does | Average | Highest | Seen in |
|---|---|---|---|---|
| 1 IRQ every line | a horizontal interrupt on every line while the 68000 runs code without loops, so it is interrupted at a different place each time | 109 | 140 | The Lawnmower Man |
| 2 long fill | one long loop writes to video memory from the vertical blank until far into the frame, with horizontal interrupts enabled but masked | 195 | 221 | Kid Chameleon |
| 3 idle loop | waits for the end of the frame in a loop, with horizontal interrupts enabled but masked | 25 | 40 | The King of Fighters '98 |
| 4 write per line | waits for each line and writes a colour and two scroll values, most of them unchanged | 226 | 226 | racing games |
| 5 status reads | reads the video chip's status thousands of times per frame | 204 | 214 | Daffy Duck in Hollywood, The Incredible Hulk |
| 6 streaming | sends tile graphics during active display, a few bytes per line | 107 | 207 | Shanghai 3, Thunder Force IV, Chuck Rock |
| 7 unrolled code | hundreds of copy instructions in a row instead of a loop, a different routine every half second | 113 | 126 | Chase H.Q. II, Super H.Q. |
| 8 new scenes | 150 routines that have never run before, every 48 frames | 108 | 130 | HardBall III |
| 9 self-modifying | a horizontal interrupt handler in RAM that changes its own instructions on every line | 44 | 64 | OutRunners, OutRun, Super Monaco GP, Comix Zone, Contra: Hard Corps |
| 10 Z80 bus | the Z80 is never idle, and the 68000 requests its bus 150 times per frame | 95 | 105 | Crystal's Pony Tale |
| 11 FM busy flag | reads the FM chip's busy flag before every write | 112 | 122 | about two thirds of all games |
| 12 tagged address | an address register holds a flag in its top byte, which the 68000 ignores, from the middle of the scene on | 107 | 118 | F1, HardBall III, Blood Shot |

Average and highest are the last line at which the 68000 was still working, as in the table above. A Genesis drops no frame in any of them.

With `debug.z64` the table has another column, N64: the frames that the N64 dropped or skipped, plus audio dropouts. It includes the moment when
UltraGen64 recompiles a scene for the first time, because a player would see that too.

What the scenes can't show is bad luck with the N64's caches. A game can become a few percent slower just because two of its routines end up in the same
cache lines, and that changes with every version.

The scenes are in `slow.c` and `slow.s`, and `slowcode.py` generates the large amounts of code for scenes 1, 3, 7, 8, 9 and 12. `slowrefs.h` has the
expected results, from the PC build of UltraGen64. Genesis Plus GX computes the same checksums, and so does Nuked-MD
in a short run of 10 frames per scene, with times within 3 lines. Scene 11's times come from Genesis Plus GX: UltraGen64 doesn't emulate the busy flag
yet, finishes sooner than a Genesis, and therefore gets TIME instead of PASS.
`make X="-DAUTO=6"` builds a ROM that starts with these scenes, and `make X="-DAUTO=6 -DCASE=2"` one that plays only scene 2.

## Graphics

`make` generates all graphics. There are no image files. Reddy, the enemies, the ship, the boulder and the plane are 3D models made of rounded
shapes (`hero.py`, `cast.py`). `model.py` lights them and renders them in 16 colours with an outline, so a new pose only takes a few angles.
`far.py`, `places.py` and `portrait.py` paint the backgrounds, and `art.py` converts everything into tiles and palettes.
