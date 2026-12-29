---
description: Known problems, what is missing, and what is written but untested.
---

# Known gaps

UltraGen64 is in development and not ready for release. This is what is known to be wrong or missing, as of 29 December 2026. Single games are on the [compatibility](/compatibility) page.

## Problems

| What | Where it was seen |
|---|---|
| Crackling sound and lag | Comix Zone and Sonic the Hedgehog 3, in the N64 emulator gopher64 |
| A crash | Comix Zone, in gopher64 |
| Dropped pictures | about 40 games, in ares |

These games started without trouble in the automatic tests, so more games may have the same problems.

## Missing

| What | Who notices |
|---|---|
| Changes within a line | effects that change a colour or register in the middle of a line show from the next one |
| Tiles rewritten in the middle of the picture | a few special effects |
| SSG-EG envelopes of the FM chip | rare |
| 50 pictures a second on an old TV | European games run at their own 50 pictures a second on every console; an old NTSC TV may not be able to show that |
| Saves on flash chips | rare |
| Sprite collision and overflow flags, read in an unusual way | a few games, and test 3 and the self-check of GENBENCH60 |
| "Queue full" of the video chip, after many quick writes | hardly anybody |
| The exception for an access to an odd address | programs with a mistake, and some copy protections |
| `TAS` on RAM, which reads but doesn't write on a Genesis | a few games depend on it |
| The sound processor's interrupt, which lasts for a whole line | sound programs whose interrupt routine is shorter than that |

The last five were found by the [self-check in GENBENCH60](test-tools.md#self-check), which says FAIL for each of them.

## Written, not tested yet

- Games above 4 MB
- Saves on EEPROM chips
- Adapters for three and four players

## Out of scope for now

The Mega CD, the 32X, and the SVP chip in Virtua Racing.

## Reporting a game that doesn't work

Name the game and its region, and say what happens and where. A picture or a film helps. Please never attach a game or a part of one, and don't link to one either.

Before you report, check that the dump is good. A file whose name contains `[b]` is a known bad dump, and it may not run in any emulator.
