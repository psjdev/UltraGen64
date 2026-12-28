# GENBENCH60

A speed and picture test for the Genesis, and a small platform game with Reddy the red panda. It runs by itself: a tour of
17 parts of four seconds each, eight for the game, then a page of results. START on the title or the results page plays the level.

The target is 60 pictures a second in every part. The page shows, for each part, the last line of the picture that was
still needed for the work (average and highest; a picture has 262 lines) and how many pictures came too late. A real Genesis loses none.

| Part | What it asks for | Average | Highest |
|---|---|---|---|
| 1 processor | sums, turned points, sorting: as many rounds as fit | 253 | 260 |
| 2 copying | as much as fits into the blank, and a hero of 128 x 128 | 162 | 218 |
| 3 80 sprites | more than the chip can show on some lines | 82 | 88 |
| 4 line scroll | both planes, every line | 81 | 87 |
| 5 column scroll | every column | 9 | 10 |
| 6 line interrupts | a colour and a scroll value on every line | 85 | 98 |
| 7 shadow and light | see-through stripes and lamps | 8 | 13 |
| 8 game | the level, played from a script | 102 | 143 |
| 9 all at once | all of the above in one scene | 115 | 122 |
| 10 3D road | hills and curves: an interrupt picks the row of the road for every line, line scroll bends it | 192 | 231 |
| 11 3D hall | floor and ceiling in perspective, by interrupts and line scroll, with pillars in front | 173 | 198 |
| 12 tilting | a ship tilted by line and column scroll together, the hero walks its deck | 77 | 86 |
| 13 fire and arms | two arms of ten balls each in 3D, in front of fire | 199 | 223 |
| 14 searchlight | a beam drawn by the processor, dot by dot, and sent whole in every picture | 196 | 245 |
| 15 chase | towards the eye; the floor is a still picture and all that moves is 15 new colours on every line | 82 | 91 |
| 16 rotation | the whole ground turns: its map is made anew in every picture, 1,120 places | 172 | 244 |
| 17 more colours | a layer of light and shadow sprites on a still picture: 129 colours at once, the palette has 64 | 24 | 31 |

Parts 1 to 9 ask for the same work in every version, so their numbers can be compared. (Part 8 needs 4 lines more since
Reddy runs 3 dots a picture instead of 2.5, so that the ground and the layers behind it move in even steps.) Parts 10 to 17 came with the second.

The first 120 bytes of the work RAM hold the part, the picture's number and the results of parts 1 to 9, the next 96 those of
10 to 17 (`out` in `main.c`). `make X="-DONLY=16"` builds a game that shows one part again and again.

## How the pictures are made

`make` draws everything. There are no picture files. Reddy, the enemies, the ship, the boulder and the plane are models made of rounded shapes
(`hero.py`, `cast.py`); `model.py` lights them and turns them into 16 colours with an outline. A new pose is a few angles.
`far.py`, `places.py` and `portrait.py` paint the scenery, and `art.py` cuts all of it into tiles and palettes for the chip.
