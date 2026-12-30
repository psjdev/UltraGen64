---
sidebar_label: Building and taking part
description: Build the emulator, the test game and this site, and get a change merged.
---

# Building and taking part

## The emulator

It needs [libdragon](https://github.com/DragonMinded/libdragon), the preview branch. Commit `39d0d609` is known to work. `N64_INST` names the place where it is installed, `/opt/libdragon` if not set.

```bash
make ultragen64.z64
python3 tools/pack.py ultragen64.z64 GAME.bin GAME.z64
```

The test game in `bench/` is already built, as `bench/bench.bin`. `bench/Makefile` names the tools to build it again.

## Without an N64 toolchain

Much of the emulator can be worked on with nothing but gcc and Python 3. This builds it for the PC and checks 14,700 pictures and their sound:

```bash
tests/pc.sh
```

## This site

The site is in `docs/`. It needs Node.js 20 or newer and pnpm.

```bash
cd docs
pnpm install
pnpm start
```

GitHub builds the site for every change to it, and publishes it on GitHub Pages from `main` (`.github/workflows/docs.yml`). It can also be hosted elsewhere: `SITE_URL` names the address, with the folder if there is one.

Diagrams are [Mermaid](https://mermaid.js.org/) text in the pages. [Pele](https://pele.run/) draws them while the site is built, so a page contains plain SVG. Every diagram needs a title, and a mistake in one stops the build:

````md
```mermaid title="What it shows"
flowchart LR
  A[Main processor]:::cpu --> B[Vector processor]:::rsp
```
````

The classes `cpu`, `rsp`, `rdp`, `mem` and `md` give a box the colour of its chip.

## Getting a change in

```mermaid title="The way of a change"
flowchart LR
  A[Branch<br/>feature/ or bugfix/]:::ext --> B[Pull request<br/>to main]:::ext
  B --> C{Checks pass?}:::cpu
  C -->|no| A
  C -->|yes| D[Merged as<br/>one commit]:::rdp
```

Three rules hold for every change:

- **No games**, no parts of them and no links to them, neither in the code nor in issues.
- **Your own work**, or work whose license fits the GPL-3.0, named in `THIRD_PARTY.md`.
- **Speed must not cost picture or sound.** A change for speed comes with numbers from before and after. A change that is meant to look or sound different says what a real console does, and how that is known.

`CONTRIBUTING.md` in the repository has the details.

## Releases

A release is published by merging a pull request, and only after games have been played with that very ROM: about 100 for a small version, the hardest ones and others picked at random, and the whole library for a big one like 1.0. The games aren't on GitHub, so the two are tied together by the ROM's checksum:

```mermaid title="The way of a release"
flowchart LR
  A[ROM built with<br/>its version in it]:::ext --> B[Games<br/>played with it]:::ext
  B --> C[Pull request with<br/>counts and checksum]:::ext
  C --> D{GitHub builds the<br/>same ROM?}:::cpu
  D -->|no| A
  D -->|yes| E[Merged: tag<br/>and release]:::rdp
```

Every ROM can be built again from its tag, bit for bit, with the same compiler and libdragon in `/opt/libdragon`. In the source archives of a release, which know nothing of the tag, name the version: `make RELEASE=v0.2.5 ultragen64.z64`.
