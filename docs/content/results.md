---
description: What has been measured so far, and what the measurements don't cover.
---

# Results

:::caution[These numbers don't prove that a game plays well]

They come from short tests in one emulator, ares. In older versions, games that dropped no frames in ares still crackled, lagged and crashed in gopher64. That is why no game is called full speed or ready here.

:::

Everything on this page was measured in ares, not on a real console. ares counts CPU and RSP cycles, including cache misses. It doesn't count the load on the RDP or the time spent waiting for shared memory.

## GENBENCH60

GENBENCH60 is a Genesis game written for this project as a benchmark. It runs through 17 scenes, each of which stresses the hardware in a different way. One of them is a level you can also play, starring Reddy the red panda. It runs in any Genesis emulator and on a real Genesis.

<div className="shots">
  <figure><Img className="shot" src="/img/bench/1.png" alt="Dots of light turning in a night sky over mountains" /><figcaption>1. Arithmetic and sorting, as much as fits into a frame</figcaption></figure>
  <figure><Img className="shot" src="/img/bench/2.png" alt="A large red panda running over blue stripes" /><figcaption>2. 7 KB of new graphics every frame</figcaption></figure>
  <figure><Img className="shot" src="/img/bench/3.png" alt="Dozens of balls, flying robots and coins over each other" /><figcaption>3. 80 sprites, more than the hardware can show on some lines</figcaption></figure>
  <figure><Img className="shot" src="/img/bench/4.png" alt="A grid of metal plates bent into waves" /><figcaption>4. Both planes scrolled line by line</figcaption></figure>
  <figure><Img className="shot" src="/img/bench/5.png" alt="Pillars at different heights over a lake" /><figcaption>5. Both planes scrolled column by column</figcaption></figure>
  <figure><Img className="shot" src="/img/bench/6.png" alt="Mountains under a sunset in bands of colour" /><figcaption>6. A horizontal interrupt on every line changes colour and scrolling</figcaption></figure>
  <figure><Img className="shot" src="/img/bench/7.png" alt="A chain of balls crossing dark and light areas" /><figcaption>7. Shadow and highlight</figcaption></figure>
  <figure><Img className="shot" src="/img/bench/8.png" alt="The red panda in a level with trees, coins and flying robots" /><figcaption>8. A level from a typical platform game</figcaption></figure>
  <figure><Img className="shot" src="/img/bench/9.png" alt="A machine with one eye over a bent grid, with balls and coins" /><figcaption>9. Everything at once</figcaption></figure>
  <figure><Img className="shot" src="/img/bench/10.png" alt="A road running to the horizon" /><figcaption>10. A road with hills and bends</figcaption></figure>
  <figure><Img className="shot" src="/img/bench/11.png" alt="A hall with columns and a patterned floor" /><figcaption>11. A floor and a ceiling in perspective</figcaption></figure>
  <figure><Img className="shot" src="/img/bench/12.png" alt="An airship leaning to one side" /><figcaption>12. A ship that tilts</figcaption></figure>
  <figure><Img className="shot" src="/img/bench/13.png" alt="A machine with two jointed arms over flames" /><figcaption>13. Jointed arms over a wall of fire</figcaption></figure>
  <figure><Img className="shot" src="/img/bench/14.png" alt="A searchlight on a flying robot over a city at night" /><figcaption>14. A cone of light that follows its target</figcaption></figure>
  <figure><Img className="shot" src="/img/bench/15.png" alt="A huge ball rolling after the red panda over a tiled plain" /><figcaption>15. A ball that grows as it rolls closer</figcaption></figure>
  <figure><Img className="shot" src="/img/bench/16.png" alt="A plane seen from above over fields and lakes" /><figcaption>16. A whole landscape rotating</figcaption></figure>
  <figure><Img className="shot" src="/img/bench/17.png" alt="A portrait of the red panda at sunset" /><figcaption>17. More colours than the palettes can hold</figcaption></figure>
</div>

The table below was measured on 29 December 2026, shortly before version 0.2.5. It shows how much of a frame's time (1/60 of a second) each chip needs on average. A chip that needs more than 100% drops frames.

| Scene | CPU | RSP | Dropped frames |
|---|---:|---:|---:|
| 1. Processor | 29% | 37% | 0 of 132 |
| 2. Copying | 46% | 37% | 0 of 245 |
| 3. 80 sprites | 32% | 72% | 0 of 246 |
| 4. Line scroll | 30% | 34% | 0 of 245 |
| 5. Column scroll | 33% | 49% | 0 of 243 |
| 6. Line interrupts | 68% | 34% | 0 of 251 |
| 7. Shadow and light | 28% | 69% | 0 of 243 |
| 8. Game | 37% | 39% | 0 of 120 |
| 9. All at once | 52% | 84% | 0 of 245 |
| 10. 3D road | 84% | 42% | 0 of 242 |
| 11. 3D hall | 72% | 40% | 0 of 243 |
| 12. Tilting | 44% | 73% | 0 of 243 |
| 13. Fire and arms | 48% | 51% | 0 of 243 |
| 14. Searchlight | 72% | 45% | 0 of 244 |
| 15. Chase | 83% | 45% | 0 of 260 |
| 16. Rotation | 50% | 53% | 0 of 244 |
| 17. More colours | 29% | 82% | 0 of 243 |

The RSP figure covers both drawing and FM sound. When the tour runs from start to finish, it drops no frames in ares. If it starts with the road scene instead, three frames are dropped there while the scene's code is still being recompiled. Frames can be dropped even when the average is below 100%, because single frames can take much longer than the average.

## Games

For version 0.3.0, 108 game files were run in ares for 33 seconds each (about 2,000 frames) with scripted button presses, counting dropped frames and audio dropouts. 42 of them are the most demanding games. The others are 30 games that were also tested with version 0.2.8, and 36 more picked at random.

| Result after 33 seconds | Files |
|---|---:|
| no dropped frames, no audio dropouts | 81 |
| less than 1% of frames dropped | 25 |
| 1% or more dropped | 0 |
| doesn't run: a damaged dump of Theme Park (U) and a modified one of Super Street Fighter II, which Genesis Plus GX can't start either | 2 |

This is not an average of the whole library, because the most demanding games were included on purpose. Scripted button presses also don't get far into a game, and later scenes can be more demanding. Virtua Racing was not in this run: its busiest races still drop many frames.

### Compared with the previous release

A change that speeds up one game can slow down another, so every release repeats many of the tests from the ones before. This is 0.3.0 compared with 0.2.8:

| | 0.2.8 | 0.3.0 |
|---|---:|---:|
| 42 most demanding games, 33 seconds each: dropped frames | 287 | 42 |
| the same games: audio dropouts | 102 | 1 |
| all 72 games tested with both releases, 33 seconds each: dropped frames | 314 | 50 |
| the same games: audio dropouts | 117 | 1 |

The 42 most demanding games also need 20% less CPU time than with 0.2.8. Lawnmower Man still drops the most frames: 8, instead of 102.

Part of the difference comes from how a scene is handled that takes too long for many frames in a row. Since 0.3.0 its sound gets up to 15% longer (2% in European games) instead of breaking off, so the game and its music run a little slower for that moment.

No game is marked as slower than before. Undead Line, Gargoyles and Techno Clash each drop one frame more than with their best earlier release.

A game counts as slower when it drops at least 1% more of its frames than with any earlier release, or has that many more audio dropouts. It stays marked until a release runs it as well as before.

### What still has to be tested

Before any game is called ready, these tests are still needed:

- all other games, which were last tested with an older version
- longer play without a crash
- the same games in gopher64
- a real console

The [compatibility](/compatibility) page shows how each game does and the newest release it was tested with.

## Accuracy

These numbers only show whether frames and audio are ready in time, not whether they are correct. The [testing](testing.md) page explains how the output is compared with other emulators and what was found.
