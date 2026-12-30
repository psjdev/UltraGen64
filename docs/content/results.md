---
description: What has been measured so far, and what the measurements leave out.
---

# Results

:::caution[These numbers don't show that a game plays well]

They come from short runs in one emulator, ares. With older versions, games that lost nothing in ares have crackled, lagged and crashed in gopher64. So no game is called full speed or ready here.

:::

Everything here was measured in ares, not on a real console. ares counts the processor's and the RSP's clocks with their caches, but neither the RDP's load nor the waiting for shared memory.

## GENBENCH60

GENBENCH60 is a Genesis game written for this project. It asks the machine for 17 different things, one after the other. The hero is Reddy, a red panda, and one of the parts is a level that you can also play. It runs on any Genesis emulator and on a real Genesis.

<div className="shots">
  <figure><img className="shot" src="/img/bench/1.png" alt="Dots of light turning in a night sky over mountains" /><figcaption>1. Arithmetic and sorting, as much as fits</figcaption></figure>
  <figure><img className="shot" src="/img/bench/2.png" alt="A large red panda running over blue stripes" /><figcaption>2. 7 KB of new picture in every frame</figcaption></figure>
  <figure><img className="shot" src="/img/bench/3.png" alt="Dozens of balls, flying robots and coins over each other" /><figcaption>3. 80 sprites, more than fit on some lines</figcaption></figure>
  <figure><img className="shot" src="/img/bench/4.png" alt="A grid of metal plates bent into waves" /><figcaption>4. Both planes scrolled line by line</figcaption></figure>
  <figure><img className="shot" src="/img/bench/5.png" alt="Pillars at different heights over a lake" /><figcaption>5. Both planes scrolled column by column</figcaption></figure>
  <figure><img className="shot" src="/img/bench/6.png" alt="Mountains under a sunset in bands of colour" /><figcaption>6. An interrupt on every line changes colour and scroll</figcaption></figure>
  <figure><img className="shot" src="/img/bench/7.png" alt="A chain of balls crossing dark and light areas" /><figcaption>7. Shadow and highlight</figcaption></figure>
  <figure><img className="shot" src="/img/bench/8.png" alt="The red panda in a level with trees, coins and flying robots" /><figcaption>8. A level, as a normal game would do it</figcaption></figure>
  <figure><img className="shot" src="/img/bench/9.png" alt="A machine with one eye over a bent grid, with balls and coins" /><figcaption>9. Everything at once</figcaption></figure>
  <figure><img className="shot" src="/img/bench/10.png" alt="A road running to the horizon" /><figcaption>10. A road with hills and bends</figcaption></figure>
  <figure><img className="shot" src="/img/bench/11.png" alt="A hall with columns and a patterned floor" /><figcaption>11. A floor and a ceiling in perspective</figcaption></figure>
  <figure><img className="shot" src="/img/bench/12.png" alt="An airship leaning to one side" /><figcaption>12. A ship that tilts</figcaption></figure>
  <figure><img className="shot" src="/img/bench/13.png" alt="A machine with two jointed arms over flames" /><figcaption>13. Jointed arms over a wall of fire</figcaption></figure>
  <figure><img className="shot" src="/img/bench/14.png" alt="A searchlight on a flying robot over a city at night" /><figcaption>14. A cone of light that follows its target</figcaption></figure>
  <figure><img className="shot" src="/img/bench/15.png" alt="A huge ball rolling after the red panda over a tiled plain" /><figcaption>15. A ball that grows as it rolls closer</figcaption></figure>
  <figure><img className="shot" src="/img/bench/16.png" alt="A plane seen from above over fields and lakes" /><figcaption>16. A whole landscape that turns</figcaption></figure>
  <figure><img className="shot" src="/img/bench/17.png" alt="A portrait of the red panda at sunset" /><figcaption>17. More colours than the palettes hold</figcaption></figure>
</div>

The table is from 29 December 2026, shortly before version 0.2.5. It shows the share of a sixtieth of a second that each chip needs on average. Above 100% a picture would be dropped.

| Part | Processor | RSP | Pictures dropped |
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

"RSP" is drawing and FM sound together. Played from the first part to the last, nothing is dropped in ares. A tour that starts with the road drops three pictures there, while that part's code is still being translated. That happens below 100% too, because these are averages and single pictures need more.

## Games

A robot played 365 game files for 33 seconds each in ares, about 2,000 pictures, and counted lost pictures and gaps in the sound. 103 files were played with version 0.2.5 itself, the other 262 with a build from just before it.

| In 33 seconds | Files |
|---|---:|
| no picture lost, no gap in the sound | 245 |
| fewer than 1% of the pictures lost | 97 |
| 1% or more lost | 22 |
| didn't start: a damaged copy, which Genesis Plus GX doesn't start either | 1 |

Two of the 22 say little about the emulator: a damaged copy of Hook, and Virtua Racing, whose extra chip is missing here. The worst of the others was The Lawnmower Man, with 12% lost. The hardest games of the library are among the 365, so they aren't an average. A robot pressing buttons doesn't get far into a game either, and later scenes can be harder.

Still to come, before any game is called ready:

- all other games, which only have a shorter test of an older version
- longer play without a crash
- the same in gopher64
- a real console

The [compatibility](/compatibility) page has the result of each game.

## Accuracy

Whether picture and sound are computed right is a separate question from whether they arrive in time. How the output is compared with other emulators, and what was found, is on the page about [testing](testing.md).
