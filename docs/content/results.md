---
description: Measured speed of UltraGen64 in the test game and in commercial games.
---

# Results

Measured on 28 December 2026, in ares. **These are not measurements of a real console.** ares counts the processor's and the RSP's clocks with their caches, but neither the RDP's load nor the waiting for shared memory.

## GENBENCH60

GENBENCH60 is a Genesis game written for this project. It asks the machine for nine different things, one after the other, and ends in a playable level. It runs on any Genesis emulator and on a real Genesis.

<div className="shots">
  <figure><img className="shot" src="/img/processor.png" alt="A cloud of turning points on a blue sky" /><figcaption>1. Arithmetic and sorting, as much as fits</figcaption></figure>
  <figure><img className="shot" src="/img/copying.png" alt="A chequered ball on a green pattern" /><figcaption>2. 7 KB of new picture in every frame</figcaption></figure>
  <figure><img className="shot" src="/img/sprites.png" alt="Dozens of balls, runners and coins over each other" /><figcaption>3. 80 sprites, more than fit on some lines</figcaption></figure>
  <figure><img className="shot" src="/img/line-scroll.png" alt="A brick grid bent into waves" /><figcaption>4. Both planes scrolled line by line</figcaption></figure>
  <figure><img className="shot" src="/img/column-scroll.png" alt="A brick grid with its columns shifted" /><figcaption>5. Both planes scrolled column by column</figcaption></figure>
  <figure><img className="shot" src="/img/line-interrupts.png" alt="Mountains under a sky in bands of blue" /><figcaption>6. An interrupt on every line changes colour and scroll</figcaption></figure>
  <figure><img className="shot" src="/img/shadow-light.png" alt="Purple balls crossing dark and light columns" /><figcaption>7. Shadow and highlight</figcaption></figure>
  <figure><img className="shot" src="/img/game.png" alt="A runner in a level with bricks and coins" /><figcaption>8. A level, as a normal game would do it</figcaption></figure>
  <figure><img className="shot" src="/img/all-at-once.png" alt="Bent brick grid, balls, coins and a stretched ball in the centre" /><figcaption>9. Everything at once</figcaption></figure>
</div>

The table shows the share of a sixtieth of a second that each chip needs on average. Above 100% a picture would be dropped.

| Part | Processor | RSP | Pictures dropped |
|---|---:|---:|---:|
| 1. Processor | 32% | 40% | 0 of 364 |
| 2. Copying | 49% | 37% | 0 of 246 |
| 3. 80 sprites | 31% | 73% | 0 of 243 |
| 4. Line scroll | 30% | 35% | 0 of 242 |
| 5. Column scroll | 36% | 68% | 0 of 241 |
| 6. Line interrupts | 68% | 34% | 0 of 250 |
| 7. Shadow and light | 28% | 70% | 0 of 242 |
| 8. Game | 39% | 39% | 0 of 482 |
| 9. All at once | 37% | 52% | 0 of 685 |

"RSP" is drawing and FM sound together. Part 9 is averaged with the results page that follows it.

## Commercial games

38 demanding games were played by a robot that presses buttons, for about half a minute each.

| Result | Games |
|---|---:|
| no picture dropped, among them Comix Zone and Thunder Force IV | 20 |
| 1 to 6 pictures dropped | 14 |
| more | 4 |

Two of the last four stand out: Alien Soldier drops about 25 as its first stage starts, and Duke Nukem 3D about 20. The largest games suffer most, because little memory is left for their translated code.

## Accuracy

Speed was not bought with picture or sound. How the output is compared with other emulators, and what was found, is on the page about [testing](testing.md).
