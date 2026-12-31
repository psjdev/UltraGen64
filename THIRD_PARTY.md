# Third-party work

Everything in this repository was written for it and is under the GNU General Public License, version 3 (see `LICENSE`),
except for the following.

- `tools/ares.patch` holds lines of [ares](https://github.com/ares-emulator/ares), Copyright (c) 2004-2025 ares team, Near
  et al, under the ISC license: permission to use, copy, modify, and/or distribute the software for any purpose with or
  without fee is granted, provided that the copyright notice and this permission notice appear in all copies. The software
  is provided "as is" and the author disclaims all warranties.
- The title text of GENBENCH60 (`bench/bench.bin`) is drawn from the DejaVu Sans font, which may be used and
  embedded freely.

The ROMs contain the [Reality Development Kit](https://github.com/n64brew/realitydevkit), formerly libdragon, which is in the public domain (Unlicense).

Tests compare with [Nuked-MD, Nuked-OPN2 and Nuked-PSG](https://github.com/nukeykt) and
[Genesis Plus GX](https://github.com/ekeeke/Genesis-Plus-GX). None of their code is in here; `tests/sound.sh` fetches it.
The 16 volume levels of the PSG in `src/sound.c` follow Nuked-PSG's values. Where a timing was measured on
Nuked-MD, the program that measures it is in `tests/beam`.
