---
sidebar_label: Building and contributing
description: How to build the emulator, GENBENCH60 and this site, and how to contribute a change.
---

# Building and contributing

## The emulator

You need the [Reality Development Kit](https://github.com/n64brew/realitydevkit) (RDK), which was called libdragon until December 2026. Commit `1b4bb921` is known to work. Set `N64_INST` to the folder where it is installed, unless that is `/opt/rdk`.

```bash
make ultragen64.z64
python3 tools/pack.py ultragen64.z64 GAME.bin GAME.z64
```

A finished build of GENBENCH60 is included as `bench/bench.bin`. To build it yourself, see `bench/Makefile` for the tools it needs.

## Without an N64 toolchain

You can work on much of the emulator with only gcc and Python 3. This command builds it for the PC and checks 18,900 frames with their sound:

```bash
tests/pc.sh
```

## This site

The source of this site is in `docs/`. You need Node.js 20 or newer and pnpm.

```bash
cd docs
pnpm install
pnpm start
```

GitHub builds the site for every change to it and publishes it to GitHub Pages from `main` (`.github/workflows/docs.yml`). To host it elsewhere, set `SITE_URL` to the address, including the folder if there is one.

Diagrams are written as [Mermaid](https://mermaid.js.org/) text in the pages. [Pele](https://pele.run/) converts them to SVG when the site is built. Every diagram needs a title, and a syntax error in a diagram stops the build:

````md
```mermaid title="What it shows"
flowchart LR
  A[CPU]:::cpu --> B[RSP]:::rsp
```
````

The classes `cpu`, `rsp`, `rdp`, `mem` and `md` give a box the colour of that chip.

## Contributing a change

```mermaid title="How a change gets merged"
flowchart LR
  A[Branch<br/>feature/ or bugfix/]:::ext --> B[Pull request<br/>to main]:::ext
  B --> C{Checks pass?}:::cpu
  C -->|no| A
  C -->|yes| D[Merged as<br/>one commit]:::rdp
```

Three rules apply to every change:

- **No games.** Don't include games, parts of games or links to them, in the code or in issues.
- **Only your own work,** or work with a license compatible with the GPL-3.0 that is listed in `THIRD_PARTY.md`.
- **Speed must not cost accuracy.** An optimisation comes with measurements from before and after. If a change is meant to alter the video or audio, explain what a real console does and how you know.

`CONTRIBUTING.md` in the repository has the details.

## Releases

A release is published by merging a pull request, and only after games have been tested with exactly that ROM. A small release needs about 100 games, some of them the most demanding ones and the rest picked at random. A major release such as 1.0 needs the whole library. The games can't be on GitHub, so the ROM's checksum connects the test results to the release:

```mermaid title="How a release is made"
flowchart LR
  A[ROM built with<br/>its version in it]:::ext --> B[Games<br/>tested with it]:::ext
  B --> C[Pull request with<br/>results and checksum]:::ext
  C --> D{GitHub builds the<br/>same ROM?}:::cpu
  D -->|no| A
  D -->|yes| E[Merged: tag<br/>and release]:::rdp
```

Every ROM can be rebuilt bit for bit from its tag, with the same compiler and the same RDK in `/opt/rdk`. Versions up to v0.3.0 were built with libdragon in `/opt/libdragon`. The source archives of a release don't contain the tag, so you have to pass the version: `make RELEASE=v0.2.5 ultragen64.z64`.
