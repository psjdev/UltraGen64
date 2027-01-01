# Games played to the end

Each folder is proof that a released UltraGen64 can be played through one game, from power-on to the end of the credits. It holds the buttons that were pressed and what came out. It holds no part of the game: you need your own file of it.

| Game | Played on | Frames | Time | Checks right | Result |
|---|---|---|---|---|---|
| [Sonic the Hedgehog (first version)](sonic-1/) | v0.2.7 | 160,590 | 45 min | 20,071 of 20,073 | Same as recorded |
| [Sonic the Hedgehog 2](sonic-2/) | v0.2.7 | 192,400 | 54 min | 24,046 of 24,050 | Same as recorded |
| [Knuckles in Sonic 2](knuckles-in-sonic-2/) | v0.2.7 | 211,977 | 59 min | 26,495 of 26,497 | Same as recorded |
| [Sonic & Knuckles](sonic-and-knuckles/) | v0.3.0 | 294,400 | 82 min | 35,940 of 36,800 | Same as recorded |
| [Sonic the Hedgehog 3 (Europe)](sonic-3/) | v0.3.0 | 368,240 | 102 min | 44,919 of 46,030 | Same as recorded |
| [Sonic 3 & Knuckles](sonic-3-and-knuckles/) | v0.3.1 | 674,400 | 188 min | 82,961 of 84,300 | Same as recorded |
| [Sonic Spinball (Europe)](spinball/) | v0.2.8 | 191,696 | 53 min | 23,915 of 23,962 | Same as recorded |
| [Dr. Robotnik's Mean Bean Machine](mean-bean-machine/) | v0.2.7 | 65,800 | 18 min | 8,225 of 8,225 | Same as recorded |

*Checks right*: every eight frames, a sum over the game's memory is compared with the one from the PC build. A few in a thousand may differ without a fault, in Sonic 3 and Sonic & Knuckles up to three in a hundred, [here is why](../docs/content/testing.md#whole-games).

## Check it yourself

```bash
python3 tools/proof.py proofs/sonic-1/v0.2.7.json YOUR_GAME.bin replay.z64
```

This downloads the released emulator, makes sure that it, the recording and your game file are the very ones of the proof, and puts them together. Then start `replay.z64` in ares, or on an N64 from a flash cart, and leave it alone for the time in the table. The last screen names the emulator's version, counts the checks, and says `Same as recorded`. With [ares set up for the tests](../docs/content/building.md), `ARES=/path/to/ares` in front of the command plays it too and prints that line.

## What it shows, and what it doesn't

- The game can be finished: nothing crashes, hangs or blocks the way in the levels that were played.
- A program searched for the buttons, with save states on the PC. The replay uses none: it starts at power-on and only presses buttons.
- It doesn't judge picture, sound or speed. [Other tests](../docs/content/testing.md) do that.
- Except in Spinball, where the levels need them, the Sonic plays don't collect the Chaos Emeralds, so the special stages and the good endings aren't covered.
- In Sonic 3, Sonic & Knuckles and the two together, some lives are lost on purpose. That sets back the game's clock, which ends a life after ten minutes.
- The runs so far were in ares, not on a console.
