import {useMemo, useState, type ReactNode} from 'react';
import Layout from '@theme/Layout';
import Link from '@docusaurus/Link';
import clsx from 'clsx';
import data from '../data/games.json';
import styles from './compatibility.module.css';

type Status = 'clean' | 'small' | 'starts' | 'problems' | 'fails' | 'no' | 'untested';
type Game = {
  title: string;
  region: string;
  status: Status;
  release: string; // the newest one whose test it got through
  note: string;
  finished: string; // the newest one that it was played to its end with
  worseThan: string; // the one it ran better with
  key: string;
};

// in the order of the buttons
const STATUS: Record<Status, {label: string; means: string}> = {
  clean: {label: 'No issues found', means: 'no dropped frames or audio dropouts'},
  small: {label: 'Minor issues', means: 'audio dropouts, or less than 1% of the frames dropped'},
  problems: {label: 'Major issues', means: '1% of the frames or more dropped, or trouble when played by hand'},
  starts: {label: 'Boots', means: 'ran for 15 seconds before 0.2.5, not tested further yet'},
  fails: {label: "Doesn't run", means: 'freezes or stays blank'},
  no: {label: 'Not supported', means: 'needs the 32X add-on'},
  untested: {label: 'Untested', means: 'not tried yet, or only with a bad dump'},
};

const plain = (s: string) =>
  s
    .toLowerCase()
    .normalize('NFD')
    .replace(/[^a-z0-9]+/g, '');

const GAMES: Game[] = (data as string[][]).map(([title, region, status, release, note, finished, worseThan]) => ({
  title,
  region,
  status: status as Status,
  release,
  note,
  finished,
  worseThan,
  key: plain(title),
}));
const COUNT = GAMES.reduce<Partial<Record<Status, number>>>((n, g) => ({...n, [g.status]: (n[g.status] ?? 0) + 1}), {});
const USED = (Object.keys(STATUS) as Status[]).filter((s) => COUNT[s]);
const FINISHED = GAMES.filter((g) => g.finished).length;
const WORSE = GAMES.filter((g) => g.worseThan).length;
const REGIONS = ['US', 'Europe', 'Japan'];
const PAGE = 50;

const soldIn = (g: Game, region: string) => g.region === 'World' || g.region.includes(region);

function Badge({status}: {status: Status}): ReactNode {
  return <span className={clsx(styles.badge, styles[status])}>{STATUS[status].label}</span>;
}

// one tag for each game: played to its end says more than having passed a short test
function Release({game}: {game: Game}): ReactNode {
  if (game.finished) return <span className={clsx(styles.tag, styles.finished)}>Finished {game.finished}</span>;
  return game.release && <span className={styles.tag}>{game.release}</span>;
}

export default function Compatibility(): ReactNode {
  const [words, setWords] = useState('');
  const [status, setStatus] = useState<Status | 'finished' | 'worse' | ''>('');
  const [region, setRegion] = useState('');
  const [page, setPage] = useState(0);

  const found = useMemo(() => {
    const key = plain(words);
    const fits = (g: Game) => !status || (status === 'finished' ? g.finished : status === 'worse' ? g.worseThan : g.status === status);
    return GAMES.filter((g) => fits(g) && (!region || soldIn(g, region)) && g.key.includes(key));
  }, [words, status, region]);
  const pages = Math.max(1, Math.ceil(found.length / PAGE));
  const shown = found.slice(page * PAGE, (page + 1) * PAGE);

  const turn = (to: number) => {
    setPage(to);
    document.getElementById('games')?.scrollIntoView();
  };

  const filter = (to: typeof status, label: string, n?: number) => (
    <button key={to} type="button" aria-pressed={status === to} onClick={() => (setStatus(status === to ? '' : to), setPage(0))}>
      {to in STATUS && <i className={styles[to]} />}
      {label} <b>{n}</b>
    </button>
  );

  return (
    <Layout title="Compatibility" description="How each Genesis game runs in UltraGen64 so far.">
      <main className={styles.main}>
        <h1>Compatibility</h1>
        <p className={styles.intro}>
          No game counts as ready yet. The results come from short automated tests in{' '}
          <Link to="https://ares-emu.net/">ares</Link>, an N64 emulator. Nothing has been tested on a real console. See also
          the <Link to="/docs/known-gaps">known issues</Link>.
        </p>

        <div className={styles.filters} role="group" aria-label="Filter by status">
          {filter('', 'All', GAMES.length)}
          {USED.map((s) => filter(s, STATUS[s].label, COUNT[s]))}
          {FINISHED > 0 && filter('finished', 'Finished', FINISHED)}
          {WORSE > 0 && filter('worse', 'Slower than before', WORSE)}
        </div>

        <details className={styles.legend}>
          <summary>What this means</summary>
          <dl>
            {USED.map((s) => (
              <div key={s}>
                <dt>
                  <Badge status={s} />
                </dt>
                <dd>{STATUS[s].means}</dd>
              </div>
            ))}
            <div>
              <dt>Release</dt>
              <dd>the newest one whose test the game got through, mostly 33 seconds of scripted play</dd>
            </div>
            <div>
              <dt>Finished</dt>
              <dd>played to its end with that release, from power-on and without save states</dd>
            </div>
            {WORSE > 0 && (
              <div>
                <dt>Slower</dt>
                <dd>drops at least 1% more frames, or has that many more audio dropouts, than with an earlier release</dd>
              </div>
            )}
            <div>
              <dt>Frames differ</dt>
              <dd>from Genesis Plus GX, another Genesis emulator: a bug in either one, or the game played out differently</dd>
            </div>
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
                <th scope="col">Release</th>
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
                    {g.worseThan && (
                      <span className={clsx(styles.tag, styles.worse)}>
                        {g.status === 'fails' ? 'Ran with' : 'Slower than'} {g.worseThan}
                      </span>
                    )}
                  </td>
                  <td>
                    <Release game={g} />
                  </td>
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
