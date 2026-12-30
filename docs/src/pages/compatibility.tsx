import {useMemo, useState, type ReactNode} from 'react';
import Layout from '@theme/Layout';
import Link from '@docusaurus/Link';
import clsx from 'clsx';
import data from '../data/games.json';
import styles from './compatibility.module.css';

type Status = 'clean' | 'small' | 'starts' | 'problems' | 'fails' | 'no' | 'untested';
type Game = {title: string; region: string; status: Status; tested: string; note: string; key: string};

// in the order of the buttons
const STATUS: Record<Status, {label: string; means: string}> = {
  clean: {label: 'Clean so far', means: 'lost no picture and had no gap in the sound in 33 seconds of play'},
  small: {label: 'Small hiccups', means: 'lost up to 19 of about 2,000 pictures in that play, or had short gaps in the sound'},
  problems: {label: 'Has problems', means: 'lost 1% of the pictures or more, or crackled, lagged or crashed when played by hand'},
  starts: {label: 'Starts', means: 'ran for 15 seconds in an older version; not judged yet for sound, even speed or longer play'},
  fails: {label: "Doesn't run", means: "stops, or the screen stays empty"},
  no: {label: 'Not supported', means: "needs an add-on or a chip that UltraGen64 doesn't have"},
  untested: {label: 'Untested', means: 'nobody has tried it, or only with a faulty copy'},
};

const plain = (s: string) =>
  s
    .toLowerCase()
    .normalize('NFD')
    .replace(/[^a-z0-9]+/g, '');

const GAMES: Game[] = (data as string[][]).map(([title, region, status, tested, note]) => ({
  title,
  region,
  status: status as Status,
  tested,
  note,
  key: plain(title),
}));
const COUNT = GAMES.reduce<Partial<Record<Status, number>>>((n, g) => ({...n, [g.status]: (n[g.status] ?? 0) + 1}), {});
const USED = (Object.keys(STATUS) as Status[]).filter((s) => COUNT[s]);
const REGIONS = ['US', 'Europe', 'Japan'];
const PAGE = 50;
const VERSION = '0.2.5';
const RETESTED = GAMES.filter((g) => g.tested.startsWith(VERSION)).length;

const soldIn = (g: Game, region: string) => g.region === 'World' || g.region.includes(region);

function Badge({status}: {status: Status}): ReactNode {
  return <span className={clsx(styles.badge, styles[status])}>{STATUS[status].label}</span>;
}

export default function Compatibility(): ReactNode {
  const [words, setWords] = useState('');
  const [status, setStatus] = useState<Status | ''>('');
  const [region, setRegion] = useState('');
  const [page, setPage] = useState(0);

  const found = useMemo(() => {
    const key = plain(words);
    return GAMES.filter((g) => (!status || g.status === status) && (!region || soldIn(g, region)) && g.key.includes(key));
  }, [words, status, region]);
  const pages = Math.max(1, Math.ceil(found.length / PAGE));
  const shown = found.slice(page * PAGE, (page + 1) * PAGE);

  const turn = (to: number) => {
    setPage(to);
    document.getElementById('games')?.scrollIntoView();
  };

  return (
    <Layout title="Compatibility" description="How each Genesis game does in UltraGen64 so far, and which ones have known problems.">
      <main className={styles.main}>
        <h1>Compatibility</h1>
        <p className={styles.intro}>
          <strong>UltraGen64 is in development, and no game is called ready yet.</strong> This list says how {GAMES.length}{' '}
          Genesis and Mega Drive games have done in tests so far. Even the best status only means that a short test found
          nothing.
        </p>
        <p className={styles.intro}>
          {RETESTED} games were tested with version {VERSION}. A robot played each for 33 seconds in{' '}
          <Link to="https://ares-emu.net/">ares</Link>, an emulator of the N64, while lost pictures and gaps in the sound were
          counted. &ldquo;{VERSION} preview&rdquo; is a build from just before the release, which lacked one last fix for a crash.
          The other games still show a shorter test of an older version, which didn&rsquo;t listen for gaps.
        </p>
        <p className={styles.intro}>
          Longer play and gopher64, a second emulator of the N64, are still to come for all of them. Nothing has been tried on
          a real console.
        </p>
        <p className={styles.intro}>
          Where more than 5% of the pictures differ from Genesis Plus GX, another Genesis emulator, the notes say so. That
          can be a fault in either, or only a game that played out differently. What is missing for all games is under{' '}
          <Link to="/docs/known-gaps">known gaps</Link>.
        </p>

        <div className={styles.filters} role="group" aria-label="Filter by status">
          <button type="button" aria-pressed={!status} onClick={() => (setStatus(''), setPage(0))}>
            All <b>{GAMES.length}</b>
          </button>
          {USED.map((s) => (
            <button key={s} type="button" aria-pressed={status === s} onClick={() => (setStatus(status === s ? '' : s), setPage(0))}>
              <i className={styles[s]} />
              {STATUS[s].label} <b>{COUNT[s]}</b>
            </button>
          ))}
        </div>

        <details className={styles.legend}>
          <summary>What the statuses mean</summary>
          <dl>
            {USED.map((s) => (
              <div key={s}>
                <dt>
                  <Badge status={s} />
                </dt>
                <dd>{STATUS[s].means}</dd>
              </div>
            ))}
          </dl>
        </details>

        <div className={styles.search}>
          <input
            type="search"
            placeholder="Search for a game"
            aria-label="Search for a game"
            value={words}
            onChange={(e) => (setWords(e.target.value), setPage(0))}
          />
          <select aria-label="Region" value={region} onChange={(e) => (setRegion(e.target.value), setPage(0))}>
            <option value="">All regions</option>
            {REGIONS.map((r) => (
              <option key={r}>{r}</option>
            ))}
          </select>
          <span id="games" className={styles.count} role="status">
            {found.length ? `${page * PAGE + 1} to ${page * PAGE + shown.length} of ${found.length}` : 'No games'}
          </span>
        </div>

        {shown.length > 0 ? (
          <table className={styles.table}>
            <thead>
              <tr>
                <th scope="col">Title</th>
                <th scope="col">Region</th>
                <th scope="col">Status</th>
                <th scope="col">Tested with</th>
                <th scope="col">Notes</th>
              </tr>
            </thead>
            <tbody>
              {shown.map((g) => (
                <tr key={g.title + g.region}>
                  <th scope="row">{g.title}</th>
                  <td>{g.region}</td>
                  <td>
                    <Badge status={g.status} />
                  </td>
                  <td>{g.tested}</td>
                  <td>{g.note}</td>
                </tr>
              ))}
            </tbody>
          </table>
        ) : (
          <p className={styles.none}>
            No game matches.{' '}
            <button type="button" onClick={() => (setWords(''), setStatus(''), setRegion(''), setPage(0))}>
              Show all games
            </button>
          </p>
        )}

        {pages > 1 && (
          <nav className={styles.pages} aria-label="Pages of the list">
            <button type="button" disabled={page === 0} onClick={() => turn(page - 1)}>
              Previous
            </button>
            <span>
              Page {page + 1} of {pages}
            </span>
            <button type="button" disabled={page === pages - 1} onClick={() => turn(page + 1)}>
              Next
            </button>
          </nav>
        )}
      </main>
    </Layout>
  );
}
