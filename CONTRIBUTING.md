# Taking part

## How changes get in

`main` always works. Every change comes on a branch of its own, or from a fork, as a pull request to `main`. The checks must
pass, and it is merged as one commit (squash). Releases are tags like `v0.1.0` with the ROM attached, see "Making a release".

A branch is named after what it does, in a few words with hyphens, behind one of these:

| Start | For | Example |
|---|---|---|
| `bugfix/` | something that was wrong | `bugfix/sprite-collisions` |
| `feature/` | something new | `feature/debug-tools` |
| `perf/` | the same, faster | `perf/chase-hq-2` |
| `docs/` | text and the website only | `docs/branch-names` |
| `release/` | a new version, see "Making a release" | `release/v0.2.5` |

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
| `tests/pc.sh` | 5,200 pictures of the test game's tour, 9,500 of its tools and 4,240 of its slowdown scenes, with their sound, on the PC build, against `tests/golden` | gcc, Python 3 |
| `tests/n64.sh` | the N64 build against the PC build, and 120,000 random stretches of 68000 code, translated against interpreted | libdragon, ares, Xvfb |
| `tests/crash.sh` | the screen after a crash: 16 ways to crash, and what its log says | libdragon, ares, Xvfb |
| `tests/sound.sh GAME.bin` | a game's sound against models of the Genesis' sound chips, by loudness and frequencies; for every change to sound | gcc, Python 3 with numpy; ares for the N64 build |
| `tests/no_games.sh` | no cartridge images in the repository | |
| `tests/release.sh` | that `tools/release.py` refuses a version that isn't complete | Python 3 |
| `tools/prof.sh` | where the time of a frame goes, by function | ares with `tools/ares.patch` |

GitHub runs `tests/pc.sh`, `tests/no_games.sh` and `tests/release.sh` on every pull request and builds the ROM; `tests/n64.sh` and `tests/crash.sh` are run by hand.

The processor's caches decide most of the speed. An unrelated change can move code and cost or gain several percent, so
measure more than one game. `src/hot.txt` sets the order of the functions. It is the result of a search over recordings of
the busiest moments of the hardest games, of about 70 others and of GENBENCH60, and `@N` lines in it hold the places when something grows a little. When functions
have grown or shrunk, `tools/places/again.sh` puts all of them back to the places that the search found (`places.txt`). After larger changes the
search can be run again: record with the patched ares (`N64_LINES`), then `tools/places/units.py`, `search.cpp` and
`layout.py`, whose first lines say how.

## Making a release

No version goes out before about 100 games have been played with it, however small the change: the hard ones and about 60 others, picked
at random and not the same each time. A big version, like `v1.0.0`, needs the whole library. The games can't be on GitHub,
so the run happens on a PC that has them, and GitHub checks that what it publishes is what was played. A release is a pull request with
two files, and merging it publishes the release. For version `v0.2.5`:

1. `tools/release.py rom v0.2.5`, on a new branch `release/v0.2.5` from `main`. It builds the ROMs with that version in them into `build/v0.2.5/`, and writes
   their SHA-256 into `releases/v0.2.5.json`. Open the pull request with that file: GitHub builds the ROMs again and says whether it
   gets the same ones, before hours go into the run. The check stays red until the next steps are done.
   libdragon has to be in `/opt/libdragon` for that, because its place gets into the ROM.
2. Run `tests/n64.sh` and `tests/crash.sh`, and play the games with the ROMs from `build/v0.2.5/`. The result is a table with a
   row for each game; `tools/release.py` says at its top what must be in it. The games that the
   [compatibility page](https://psjdev.github.io/UltraGen64/compatibility) marks as slower are always among them.
3. `tools/release.py record v0.2.5 TABLE GAMES`, with the folder of the games. It refuses the table if a game has no row or was played
   with other ROMs. Only the counts go into the repository, no list of files.
4. Compare every game with the releases before it, over the same play. One that loses at least 1% more pictures, or that many more gaps in the
   sound, is slower. Look for what the slower ones have in common and repair that for all games, without code for a single one. What is
   still slower when the version goes out is named in its notes and marked on the compatibility page (`docs/src/data/games.json`),
   until a later version plays it as well as before.
5. Write what is new, and the known gaps, into `releases/v0.2.5.md`.
6. When the check is green, its page shows the text of the release. Merging makes the tag and publishes `ultragen64.z64`, GENBENCH60
   for both consoles, `pack.py` and their sums, with the counts and the list of changes below the notes.

If something in the emulator changes on `main` before the merge, the ROMs differ and the version is refused; start again at 1. Versions
with a hyphen, like `v0.3.0-beta.1`, are published as pre-releases.

When publishing itself fails after the merge, choose "Re-run failed jobs" on that run's page: it still has the files that were checked.
Starting "release" on `main` by hand builds what is on `main` then, and works only while the emulator hasn't changed since. To take a
release back, delete it on GitHub but keep its tag. Without the tag it would be published again.
