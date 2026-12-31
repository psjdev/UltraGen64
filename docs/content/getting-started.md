---
description: How to combine a Genesis game with the emulator and play it from a flash cartridge or in ares.
---

# Getting started

You need the UltraGen64 ROM, a dump of a Genesis game you own, and Python 3. UltraGen64 doesn't come with any games.

:::caution[In development]

Expect dropped frames, audio dropouts and possibly a crash. Read the [known issues](known-gaps.md) first, and keep a copy of any save you care about.

:::

## Add a game to the ROM

```bash
python3 tools/pack.py ultragen64.z64 GAME.bin GAME.z64
```

Copy `GAME.z64` to your flash cartridge's SD card, or open it in ares. The script places the game 2 MB into the file, which is also where N64FlashcartMenu loads games for external emulators.

| | |
|---|---|
| ROM formats | plain dumps (`.bin`, `.md`, `.gen`) and Super Magic Drive dumps (`.smd`), detected by their contents |
| Maximum size | 5 MB |
| Required | the Expansion Pak |
| Boot time | games appear half a second to a second late, because the emulator [recompiles their code first](processors/finding-code.md) |

## Controls

| Genesis controller | N64 controller |
|---|---|
| D-pad | analog stick or D-pad |
| A | B |
| B | A |
| C | C-down or R |
| X, Y, Z | C-left, C-up, C-right |
| Start | Start |
| Mode | L |

Controllers 1 and 2 work and act as six-button controllers. A few older games don't cope with six buttons. For those, hold **L** while the game starts to switch to three-button controllers.

## Saves

Games with battery-backed saves use the N64 cartridge's 32 KB of save memory. The emulator writes the save half a second after the game last changed it, so wait a moment before you switch off the console.

## If it crashes

You will see a page with a red bar at the top. Take a photo of the whole page and attach it to your report, together with what you were doing at the time. The page contains [everything needed](testing.md#when-it-crashes) to track down the crash.
