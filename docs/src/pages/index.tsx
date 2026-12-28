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
          <div className={styles.words}>
            <h1>A Genesis emulator written for the Nintendo 64&rsquo;s own chips</h1>
            <p>
              UltraGen64 translates the game&rsquo;s program, draws on the vector processor, and counts every clock on the
              way. This site explains how.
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
          <figure className={styles.screen}>
            <img src="/img/game.png" width="320" height="224" alt="A runner in a red cap jumps past bricks and coins" />
            <figcaption>GENBENCH60, the project&rsquo;s own test game</figcaption>
          </figure>
        </header>

        <section className={styles.section}>
          <h2>Five Genesis parts, three N64 chips</h2>
          <ul className={styles.chips}>
            {chips.map((c) => (
              <li key={c.genesis + c.job}>
                <Link to={c.to}>
                  <span className={styles.from}>
                    <strong>{c.genesis}</strong> {c.job}
                  </span>
                  <span className={styles.how}>{c.how}</span>
                  <span className={`chip chip--${c.n64}`}>{names[c.n64]}</span>
                </Link>
              </li>
            ))}
          </ul>
        </section>

        <section className={styles.section}>
          <h2>Where it stands</h2>
          <p className={styles.status}>
            In a PC emulator of the N64, the test game and 20 of 38 demanding commercial games run without dropping a
            picture. It has not been run on a real console yet, which will be slower.{' '}
            <Link to="/docs/results">See the results</Link> or <Link to="/docs/compatibility">what is missing</Link>.
          </p>
        </section>
      </main>
    </Layout>
  );
}
