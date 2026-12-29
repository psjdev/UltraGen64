# Taking part

## How changes get in

`main` always works. Every change comes on a branch of its own, or from a fork, as a pull request to `main`. The checks must
pass, and it is merged as one commit (squash). Releases are tags like `v0.1.0` with the ROM attached.

A branch is named after what it does, in a few words with hyphens, behind one of these:

| Start | For | Example |
|---|---|---|
| `bugfix/` | something that was wrong | `bugfix/sprite-collisions` |
| `feature/` | something new | `feature/debug-tools` |
| `perf/` | the same, faster | `perf/chase-hq-2` |
| `docs/` | text and the website only | `docs/branch-names` |

## House rules

- **No games.** No cartridge images, parts of them, or links to them, neither in the code nor in issues. Name the game, its
  region and what happens; a picture or film helps.
- **Your own work**, or work whose license fits GPL-3.0, named in `THIRD_PARTY.md`. Code and tables of emulators that forbid
  commercial use (Genesis Plus GX, for one) don't fit. By sending a change you agree to publish it under GPL-3.0.
- **Speed must not cost picture or sound.** A change for speed comes with numbers from before and after, and leaves
  `tests/pc.sh` as it was. A change that is meant to look or sound different runs `tests/pc.sh update` and says what a real
  console does and how that is known.

## Checks

| Command | What it does | Needs |
|---|---|---|
| `tests/pc.sh` | 5,200 pictures of the test game's tour and 9,500 of its tools, with their sound, on the PC build, against `tests/golden` | gcc, Python 3 |
| `tests/n64.sh` | the N64 build against the PC build, and 120,000 random stretches of 68000 code, translated against interpreted | libdragon, ares, Xvfb |
| `tests/crash.sh` | the screen after a crash: 16 ways to crash, and what its log says | libdragon, ares, Xvfb |
| `tests/no_games.sh` | no cartridge images in the repository | |
| `tools/prof.sh` | where the time of a frame goes, by function | ares with `tools/ares.patch` |

GitHub runs `tests/pc.sh` and `tests/no_games.sh` on every pull request and builds the ROM; `tests/n64.sh` and `tests/crash.sh` are run by hand.

The processor's caches decide most of the speed. An unrelated change can move code and cost or gain several percent, so
measure more than one game. `src/hot.txt` sets the order of the functions. It is the result of a search over recordings of
what runs in about 180 games, and `@N` lines in it hold the places when something grows a little. When functions
have grown or shrunk, `tools/places/again.sh` puts all of them back to the places that the search found (`places.txt`). After larger changes the
search can be run again: record with the patched ares (`N64_LINES`), then `tools/places/units.py`, `search.cpp` and
`layout.py`, whose first lines say how.
