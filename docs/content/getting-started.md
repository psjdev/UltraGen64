---
description: Put a Genesis game behind the emulator and play it from a flash cartridge or in ares.
---

# Getting started

You need a dump of a Genesis game that you own, the emulator's ROM, and Python 3. No games come with UltraGen64.

:::caution[In development]

Expect lost pictures, short gaps in the sound, and maybe a crash. See [known gaps](known-gaps.md) before you try it. Keep copies of saved games that matter to you.

:::

## Put a game into the ROM

```bash
python3 tools/pack.py ultragen64.z64 GAME.bin GAME.z64
```

The game is placed 2 MB into the file. That is also where N64FlashcartMenu loads games for outside emulators. Copy `GAME.z64` to the flash cartridge's SD card, or open it in ares.

| | |
|---|---|
| Formats | plain dumps (`.bin`, `.md`, `.gen`) and Super Magic Drive dumps (`.smd`), told apart by their contents |
| Size | up to 5 MB |
| Needed | the Expansion Pak |
| Start | the picture comes half a second to a second late, because the game's code is [found and translated first](processors/finding-code.md) |

## Controls

| Genesis pad | N64 controller |
|---|---|
| Directions | control stick or cross pad |
| A | B |
| B | A |
| C | C-down or R |
| X, Y, Z | C-left, C-up, C-right |
| Start | Start |
| Mode | L |

Controllers 1 and 2 work, as six-button pads. A few old games are confused by six buttons: hold **L** while the game starts to have three-button pads instead.

## Saved games

Games with battery memory save into the N64 cartridge's own 32 KB of save memory. The emulator writes it half a second after the game's last change, so wait a moment before switching off.

## If it crashes

A page with a red bar at the top comes up. Please take a photo of the whole page and attach it to your report, with what you did just before. It has [all that is needed](testing.md#when-it-crashes) to find the place.
