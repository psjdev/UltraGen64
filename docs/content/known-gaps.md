---
description: Known problems, what is missing, and what is written but untested.
---

# Known gaps

UltraGen64 is in development, and 0.2.6 is an early version. This is what is known to be wrong or missing in it, as of 30 December 2026. Single games are on the [compatibility](/compatibility) page.

## Problems

| What | Where it was seen |
|---|---|
| Lost pictures, mostly with short gaps in the sound | 41 of the 102 game files played for 33 seconds in ares with 0.2.6. 11 of them lost 1% of their pictures or more |
| Slower than with 0.2.5 | The King of Fighters '98 (unlicensed), Burning Force, NHL 97 and NBA Live 97. The [compatibility](/compatibility) page marks games that a release made slower |
| Crackling sound and lag | Comix Zone and Sonic the Hedgehog 3 in the N64 emulator gopher64, with version 0.2.3. Causes were found and fixed in 0.2.4, but nobody has played these games there again yet |
| A crash | Comix Zone in gopher64, with a version before 0.2.4. The exact cause is open |

Several ways to stop for good were fixed in 0.2.5. Most games have only been played for seconds, so more may be left. One, Sonic the Hedgehog, has been played from power-on to its end, with 0.2.6 in ares.

## Missing

| What | Who notices |
|---|---|
| Changes within a line | effects that change a colour or register in the middle of a line show from the next one |
| Tiles or maps rewritten just behind the line being drawn: a picture has one cut, so a few cells near it show too early or too late | a few games, mostly some dozen dots |
| 50 pictures a second on an old TV | European games run at their own 50 pictures a second on every console; an old NTSC TV may not be able to show that |
| Saves on flash chips | rare |
| Fills of colour or scroll memory by the video chip: they write the word that started them, where a Genesis takes an older one | 3 of 947 game files in their first 10 seconds |
| Sprite collision and overflow flags, read in an unusual way | a few games, and test 3 of GENBENCH60 |
| The exception for an access to an odd address, where a register holds the address and the code is translated (a fixed address is noticed) | programs with a mistake, and some copy protections |

Everything the [self-check in GENBENCH60](test-tools.md#self-check) asks for is answered as on a Genesis.

## Tested, but not with everything

- Games above 4 MB: only with a cartridge of 5 MB of our own (`tests/banks.py`), as no real game of that size was at hand. 5 MB is the most
- Saves on EEPROM chips: 14 games wrote the same as in Genesis Plus GX, but for 4 bytes in one. The N64 build wrote the same in 5 of them, one for each kind of wiring, and 4 of those were seen to load it again in ares
- Adapters for three and four players: compared with Genesis Plus GX on a PC, and two games on the N64 build in ares. Nobody has played with four real controllers yet
- Virtua Racing: the cartridge's own processor, the SVP, is emulated (`src/svp.c`), and the game shows and plays as in Genesis Plus GX, but on the N64 its busiest races reach about two thirds of full speed; logo, menus and rankings run at full speed. The clocks per instruction follow measurements on a real cartridge; waiting for its memory is not counted

## Out of scope for now

The Mega CD and the 32X.

## Reporting a game that doesn't work

Name the game and its region, and say what happens and where. A picture or a film helps. Please never attach a game or a part of one, and don't link to one either.

Before you report, check that the dump is good. A file whose name contains `[b]` is a known bad dump, and it may not run in any emulator.
