# Contributing

## Branches and pull requests

`main` always works. Every change is made on its own branch, or in a fork, and submitted as a pull request to `main`. The checks have to pass,
and the pull request is merged as a single commit (squash). Releases are tags such as `v0.1.0` with the ROM attached; see "Making a release".

Name your branch after what it does, in a few words with hyphens, starting with one of these prefixes:

| Prefix | For | Example |
|---|---|---|
| `bugfix/` | fixing a bug | `bugfix/sprite-collisions` |
| `feature/` | something new | `feature/debug-tools` |
| `perf/` | the same behaviour, but faster | `perf/chase-hq-2` |
| `docs/` | documentation and the website only | `docs/branch-names` |
| `release/` | a new version, see "Making a release" | `release/v0.2.5` |

## Rules

- **No games.** Don't include cartridge images, parts of them or links to them, in the code or in issues. To report a problem, name the game and
  its region and describe what happens. A screenshot or video helps.
- **Only your own work,** or work with a license compatible with the GPL-3.0 that is listed in `THIRD_PARTY.md`. Code and tables from emulators
  that forbid commercial use, such as Genesis Plus GX, can't be used. By submitting a change you agree to publish it under the GPL-3.0.
- **Speed must not cost accuracy.** An optimisation comes with measurements from before and after, and doesn't change the results of
  `tests/pc.sh`. If a change is meant to alter the video or audio, run `tests/pc.sh update` and explain what a real console does and how you know.

## Tests

| Command | What it tests | Requires |
|---|---|---|
| `tests/pc.sh` | 5,200 frames of the GENBENCH60 tour, 9,500 of its tools and 4,240 of its slowdown scenes, with sound, in the PC build, against `tests/golden` | gcc, Python 3 |
| `tests/n64.sh` | the N64 build against the PC build, and 120,000 random blocks of 68000 code, recompiled against interpreted | the RDK, ares, Xvfb |
| `tests/crash.sh` | the crash screen and its log, for 16 types of crash | the RDK, ares, Xvfb |
| `tests/sound.sh GAME.bin` | a game's sound against simulations of the Genesis' sound chips, by loudness and frequency. Run it for every change to sound | gcc, Python 3 with numpy; ares for the N64 build |
| `tests/no_games.sh` | that the repository contains no cartridge images | |
| `tests/release.sh` | that `tools/release.py` rejects incomplete releases | Python 3 |
| `tools/prof.sh` | how much time each function takes in a frame | ares with `tools/ares.patch` |

GitHub runs `tests/pc.sh`, `tests/no_games.sh` and `tests/release.sh` on every pull request and builds the ROM. `tests/n64.sh` and
`tests/crash.sh` are run by hand.

## Performance and code placement

Most of the speed depends on the CPU's caches. Even an unrelated change can move code and make a game several percent faster or slower, so
always measure more than one game.

`src/hot.txt` sets the order of the functions in memory. It is the result of a search over recordings of 157 game scenes, including the busiest
moments of the most demanding games and GENBENCH60. The `@N` lines keep functions in place when others grow a little.

- After functions have grown or shrunk, run `tools/places/again.sh`. It moves all of them back to the positions found by the search
  (`places.txt`).
- After larger changes, repeat the search: record each game's slowest frames and a few ordinary ones with the patched ares (`N64_LINES`), then run `tools/places/units.py`, `search.cpp` and
  `layout.py`. The comments at the top of each file explain how.

## Making a release

Every release is tested with about 100 games first, however small the change: the most demanding ones and about 60 others picked at random,
different ones each time. A major version such as `v1.0.0` needs the whole library. The games can't be on GitHub, so the tests run on a PC
that has them, and GitHub checks that the published ROMs are the ones that were tested.

Which number goes up: the middle one for new features and for large changes to the engine (`v0.2.8` to `v0.3.0`), the last one for a
release that only fixes things (`v0.3.0` to `v0.3.1`).

A release is a pull request with two files. Merging it publishes the release. For version `v0.2.5`:

1. **Build the ROMs.** On a new branch `release/v0.2.5` from `main`, run `tools/release.py rom v0.2.5`. It builds the ROMs with that version
   number into `build/v0.2.5/` and writes their SHA-256 hashes to `releases/v0.2.5.json`. The RDK has to be in `/opt/rdk`, because its
   path ends up in the ROM. Open the pull request with this file. GitHub then rebuilds the ROMs and reports whether they are identical, before
   you spend hours on testing. The check stays red until the remaining steps are done.
2. **Test.** Run `tests/n64.sh` and `tests/crash.sh`, and test the games with the ROMs from `build/v0.2.5/`. Always include the games marked as
   slower on the [compatibility page](https://psjdev.github.io/UltraGen64/compatibility). The result is a table with one row per game. The
   comment at the top of `tools/release.py` lists the columns it needs.
3. **Record the results.** Run `tools/release.py record v0.2.5 TABLE GAMES`, where `GAMES` is the folder with the games. It rejects the table if
   a game has no row or was tested with different ROMs. Only the totals are stored in the repository, not the list of files.
4. **Compare with earlier releases,** using the same test for each game. A game is slower if it drops at least 1% more frames, or has that many
   more audio dropouts. Find out what the slower games have in common and fix it for all games, without code for a single one. Games that are
   still slower at release are named in the release notes and marked on the compatibility page (`docs/src/data/games.json`), until a later
   version runs them as well as before.
5. **Write the release notes** in `releases/v0.2.5.md`: what is new, and the known issues.
6. **Merge.** When the check is green, its page shows the release text. Merging creates the tag and publishes `ultragen64.z64`, GENBENCH60 for
   both consoles, `pack.py` and their checksums. The test results and the list of changes are added below the notes.

If the emulator changes on `main` before the merge, the ROMs no longer match and the release is rejected. Start again at step 1. Versions with
a hyphen, such as `v0.3.0-beta.1`, are published as pre-releases.

If publishing fails after the merge, choose "Re-run failed jobs" on that run's page, which still has the files that were checked. You can also
start the "release" workflow on `main` by hand. It builds whatever is on `main` at that point, so it only works if the emulator hasn't changed
since. To withdraw a release, delete it on GitHub but keep its tag. Without the tag, it would be published again.
