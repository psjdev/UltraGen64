import React, {type ReactNode} from 'react';
import Link from '@docusaurus/Link';
import Layout from '@theme/Layout';
import Img from '@site/src/components/Img';
import Wordmark from '@site/src/components/Wordmark';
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
    <Layout description="UltraGen64 plays Genesis games on a Nintendo 64. In development. How it is built and how it works.">
      <main>
        <header className={styles.hero}>
          <h1 className={styles.name}>
            <Wordmark />
          </h1>
          <div className={styles.words}>
            <p className={styles.claim}>A Genesis inside your Nintendo&nbsp;64</p>
            <p>
              An emulator written for the N64&rsquo;s own chips. It translates the game&rsquo;s program, draws on the
              vector processor, and counts every clock on the way. It is still in development. This site explains how
              it works.
            </p>
            <div className={styles.buttons}>
              <Link className="button button--primary button--lg" to="/docs/architecture/overview">
                See how it works
              </Link>
              <Link className="button button--secondary button--lg" to="/compatibility">
                Where it stands
              </Link>
            </div>
          </div>
          <Img src="/img/pads.svg" width="700" height="600" alt="A black Genesis controller with three buttons and a grey Nintendo 64 controller, in front of stripes in blue, green, yellow and red" />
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
            <Img src="/img/game.png" width="320" height="224" alt="A red panda with goggles leaps between floating islands and coins" />
            <figcaption>GENBENCH60, the project&rsquo;s own test game</figcaption>
          </figure>
          <div>
            <h2>Where it stands</h2>
            <p>
            <strong>UltraGen64 is in development, and no game is ready yet.</strong> Most games start, and many lose nothing in a
            short test. Demanding ones still lose pictures and sound. It has not been run on a real console yet. See{' '}
            <Link to="/compatibility">what each game does so far</Link>, <Link to="/docs/results">the measurements</Link> or{' '}
            <Link to="/docs/known-gaps">what is missing</Link>.
          </p>
          </div>
        </section>
      </main>
    </Layout>
  );
}
