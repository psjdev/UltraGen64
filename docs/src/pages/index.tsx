import React, {type ReactNode} from 'react';
import Link from '@docusaurus/Link';
import Layout from '@theme/Layout';
import styles from './index.module.css';

const chips: {genesis: string; job: string; how: string; n64: 'cpu' | 'rsp' | 'rdp'; to: string}[] = [
  {genesis: '68000', job: 'runs the game', how: 'translated to native code', n64: 'cpu', to: '/docs/processors/m68k'},
  {genesis: 'Z80', job: 'plays the music', how: 'translated to native code', n64: 'cpu', to: '/docs/processors/z80'},
  {genesis: 'PSG', job: 'square waves and noise', how: 'added up edge by edge', n64: 'cpu', to: '/docs/sound'},
  {genesis: 'YM2612', job: 'six FM voices', how: 'one vector lane a voice', n64: 'rsp', to: '/docs/sound'},
  {genesis: 'VDP', job: 'planes and sprites', how: 'drawn eight pixels at a time', n64: 'rsp', to: '/docs/video/drawing'},
  {genesis: 'VDP', job: '64 colours', how: 'looked up while copying', n64: 'rdp', to: '/docs/video/drawing'},
];
const names = {cpu: 'VR4300', rsp: 'RSP', rdp: 'RDP'};

export default function Home(): ReactNode {
  return (
    <Layout description="UltraGen64 plays Genesis games on a Nintendo 64. How it is built, how it works and how fast it is.">
      <main>
        <header className={styles.hero}>
          <picture>
            <source media="(max-width: 1100px)" srcSet="/img/console-tall.webp" width="1200" height="960" />
            <img
              src="/img/console.webp"
              width="2400"
              height="1150"
              alt="A console that is half Genesis, half Nintendo 64: a glossy black disc with a cartridge on a grey body with four coloured sockets. It stands on a grid that turns into mountains of polygons."
            />
          </picture>
          <div className={styles.words}>
            <h1>A Genesis inside your Nintendo&nbsp;64</h1>
            <p>
              UltraGen64 is an emulator written for the N64&rsquo;s own chips. It translates the game&rsquo;s program,
              draws on the vector processor, and counts every clock on the way. This site explains how.
            </p>
            <div className={styles.buttons}>
              <Link className="button button--primary button--lg" to="/docs/architecture/overview">
                See how it works
              </Link>
              <Link className="button button--secondary button--lg" to="/docs/getting-started">
                Play a game
              </Link>
            </div>
          </div>
        </header>

        <section className={styles.section}>
          <h2>Five Genesis parts, three N64 chips</h2>
          <ul className={styles.chips}>
            {chips.map((c) => (
              <li key={c.genesis + c.job} className={styles[c.n64]}>
                <Link to={c.to}>
                  <strong className={styles.from}>{c.genesis}</strong>
                  <span className={styles.wire}>
                    <span>{c.job}</span> <span>{c.how}</span>
                  </span>
                  <strong className={styles.to}>{names[c.n64]}</strong>
                </Link>
              </li>
            ))}
          </ul>
        </section>

        <section className={`${styles.section} ${styles.stand}`}>
          <figure>
            <img src="/img/game.png" width="320" height="224" alt="A runner in a red cap jumps past bricks and coins" />
            <figcaption>GENBENCH60, the project&rsquo;s own test game</figcaption>
          </figure>
          <div>
            <h2>Where it stands</h2>
            <p>
            In a PC emulator of the N64, the test game and 20 of 38 demanding commercial games run without dropping a
            picture. It has not been run on a real console yet, which will be slower.{' '}
            <Link to="/docs/results">See the results</Link> or <Link to="/docs/compatibility">what is missing</Link>.
          </p>
          </div>
        </section>
      </main>
    </Layout>
  );
}
