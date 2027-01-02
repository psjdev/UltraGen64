---
sidebar_label: Known issues
description: Known problems, missing features, and features that have had little testing.
---

# Known issues

This page lists what is known to be broken or missing in version 0.3.4, as of 2 January 2027. For individual games, see the [compatibility](/compatibility) page.

## Problems

| Problem | Where it was seen |
|---|---|
| Dropped frames | 21 of the 114 game files that were tested with 0.3.4 for 33 seconds each in ares, at most 6 frames each. Scenes that take too long also slow down the sound |
| Very slow play | Devilish (U) [b1], once its sound program has crashed. That depends on the buttons pressed, and the sound program crashes in Genesis Plus GX too |
| One short stall | Three or four dropped frames when the memory for recompiled code is full for the first time. In Sonic Spinball that happened after about 45 minutes |
| Black screen | Two damaged or modified dumps: Madden NFL 95 - Superbowl Hack [h1], also in Genesis Plus GX, and Wayne's World (U) [b1] after its first screens |
| Crackling audio and lag | Comix Zone and Sonic the Hedgehog 3 in the N64 emulator gopher64, with version 0.2.3. The causes that were found were fixed in 0.2.4, but the games haven't been tested there again |
| A crash | Comix Zone in gopher64, with a version before 0.2.4. The exact cause is unknown |

Version 0.2.5 fixed several freezes. Most games have only been tested for a few seconds, so there may be more. Eight games have been played from power-on to the end in ares, with versions from 0.2.7 to 0.3.1: Sonic the Hedgehog, Sonic the Hedgehog 2, Sonic the Hedgehog 3, Sonic & Knuckles, Sonic 3 & Knuckles, Knuckles in Sonic 2, Dr. Robotnik's Mean Bean Machine and Sonic Spinball.

Version 0.3.1 fixed two faults of 0.3.0: a long game could restart by itself, as Sonic 3 & Knuckles did after 36 minutes, and the picture stayed black in gopher64. Version 0.3.2 fixed a rare crash that could happen when old recompiled code was cleared from memory. Version 0.3.3 fixed two more, which needed recompiled code that had been moved.

## Missing features

| Missing | What it affects |
|---|---|
| Changes in the middle of a line | when a game changes a colour or register partway through a line, UltraGen64 changes the whole line or starts with the next one, whichever is closer. In 947 game files, 900 frames each, about 20 show this in more than 20 frames. It affects one or two lines of a frame, mostly fewer than 200 pixels |
| Tiles rewritten at several points during one frame: the frame is split only once, so a few tiles near these lines change too early or too late | a few games, mostly some dozen pixels |
| European games on old NTSC TVs | these games run at their original 50 frames per second on every console, and an old NTSC TV may not be able to display that |
| Saves on flash chips | homebrew only: none of the 947 game files used for testing writes to a flash chip in its first 30 seconds |
| Colour or scroll memory filled by the video chip: the value that started the fill is written, where a Genesis takes an older one | 3 of 947 game files in their first 10 seconds |
| Sprite collision and overflow flags, when read in an unusual way | a few games, and test 3 of GENBENCH60 |
| Address error exceptions in recompiled code when the odd address comes from a register (fixed addresses are detected) | programs with bugs, and some copy protection |

UltraGen64 passes every check in the [GENBENCH60 self-check](test-tools.md#self-check).

## Features with little testing

- **Games larger than 4 MB** have only been tested with a 5 MB cartridge image made for this project (`tests/banks.py`), because no real game of that size was available. 5 MB is the maximum.
- **EEPROM saves:** 14 games wrote the same data as in Genesis Plus GX, apart from 4 bytes in one of them, which are random numbers that depend on when a button is pressed. The N64 build wrote the same data in 5 of these games, one for each type of wiring, and 4 of them were seen to load the save again in ares.
- **Three and four player adapters:** since version 0.2.8, UltraGen64 recognizes which adapter a game supports by the way it looks for one, and no longer by the header. This was tested on a PC with 151 game files. The adapters themselves were compared with Genesis Plus GX on a PC, and three games were tried on the N64 build in ares. Nobody has played with four real controllers yet.
- **Virtua Racing** plays as in Genesis Plus GX. Its cartridge contains an extra processor, the SVP, which is emulated in `src/svp.c`. The logo, menus and rankings run at full speed on the N64, but the busiest races only reach about two thirds of it. The cycle counts for each instruction follow measurements from a real cartridge. Time spent waiting for the cartridge's memory is not counted.

## Not planned for now

The Mega CD and the 32X.

## Reporting a problem

Name the game and its region, and describe what happens and where. A screenshot or a video helps. Never attach a game or part of one, and don't link to one either.

Check first that your dump is good. If its file name contains `[b]`, it is a known bad dump and may not run in any emulator.
