import {useMemo, useState, type ReactNode} from 'react';
import Layout from '@theme/Layout';
import Link from '@docusaurus/Link';
import clsx from 'clsx';
import data from '../data/games.json';
import styles from './compatibility.module.css';

type Status = 'clean' | 'small' | 'starts' | 'problems' | 'fails' | 'no' | 'untested';
type Run = {version: string; seconds: number; lost: number; gaps: number; status: Status};
type Change = {kind: 'slower' | 'faster' | 'broken'; than: string; note: string};
type Finish = {version: string; minutes: number; lost: number; gaps: number};
type Game = {
  title: string;
  region: string;
  status: Status;
  tested: string;
  note: string;
  runs: Run[]; // one for each release that played it, newest first
  change?: Change; // of the newest run
  finish?: Finish; // the newest release that played it to its end
  key: string;
};
type Row = [string, string, string, string, string, [string, number, number, number][], [string, string, string] | null, [string, number, number, number][]];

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

// the same limits as in the list itself: 1% of the 60 pictures a second
const judge = (seconds: number, lost: number, gaps: number): Status =>
  !seconds ? 'fails' : lost >= seconds * 0.6 ? 'problems' : lost + gaps ? 'small' : 'clean';

const count = (n: number, one: string, many: string) => `${n} ${n === 1 ? one : many}`;

const tell = (r: Run) =>
  r.seconds ? `${count(r.lost, 'lost picture', 'lost pictures')}, ${count(r.gaps, 'gap', 'gaps')} in the sound in ${r.seconds} seconds` : "didn't run";

const GAMES: Game[] = (data as unknown as Row[]).map(([title, region, status, tested, note, runs, change, finished]) => ({
  title,
  region,
  status: status as Status,
  tested,
  note,
  runs: runs
    .map(([version, seconds, lost, gaps]) => ({version, seconds, lost, gaps, status: judge(seconds, lost, gaps)}))
    .reverse(),
  change: change ? {kind: change[0] as Change['kind'], than: change[1], note: change[2]} : undefined,
  finish: finished.map(([version, minutes, lost, gaps]) => ({version, minutes, lost, gaps})).at(-1),
  key: plain(title),
}));

const CHANGE: Record<Change['kind'], (than: string) => string> = {
  broken: (than) => `Ran with ${than}`,
  slower: (than) => `Slower than ${than}`,
  faster: (than) => `Faster than ${than}`,
};
const isWorse = (g: Game) => !!g.change && g.change.kind !== 'faster';
const isFaster = (g: Game) => g.change?.kind === 'faster';

const STATUSES = Object.keys(STATUS) as Status[];
const REGIONS = ['US', 'Europe', 'Japan'];
const PAGE = 50;

const byNumber = (a: string, b: string) => b.localeCompare(a, 'en', {numeric: true});
const full = (v: string) => !v.includes(' '); // "0.2.5 preview" was no release
const RELEASES = [...new Set(GAMES.flatMap((g) => g.runs.map((r) => r.version)))].sort(
  (a, b) => byNumber(a.split(' ')[0], b.split(' ')[0]) || Number(full(b)) - Number(full(a)),
);
const VERSION = RELEASES[0];

// the list as one release left it: only the games that were played with it, with what they did then
const asOf = (version: string): Game[] =>
  GAMES.flatMap((g) => {
    const run = g.runs.find((r) => r.version === version);
    if (!run) return [];
    const finish = g.finish?.version === version ? g.finish : undefined;
    return [run === g.runs[0] ? {...g, finish} : {...g, status: run.status, note: tell(run), change: undefined, finish}];
  });

const soldIn = (g: Game, region: string) => g.region === 'World' || g.region.includes(region);

function Badge({status}: {status: Status}): ReactNode {
  return <span className={clsx(styles.badge, styles[status])}>{STATUS[status].label}</span>;
}

function ChangeTag({change}: {change: Change}): ReactNode {
  return <span className={clsx(styles.change, styles[change.kind])}>{CHANGE[change.kind](change.than)}</span>;
}

function Releases({game}: {game: Game}): ReactNode {
  if (!game.runs.length) return game.tested;
  return (
    <ul className={styles.releases}>
      {game.runs.map((r) => (
        <li key={r.version} className={styles[r.status]} title={`${r.version}: ${tell(r)}`}>
          {r.version}
          <span className={styles.spoken}>: {tell(r)}</span>
        </li>
      ))}
    </ul>
  );
}

export default function Compatibility(): ReactNode {
  const [words, setWords] = useState('');
  const [status, setStatus] = useState<Status | 'finished' | 'worse' | 'faster' | ''>('');
  const [release, setRelease] = useState('');
  const [region, setRegion] = useState('');
  const [page, setPage] = useState(0);

  const games = useMemo(() => (release ? asOf(release) : GAMES), [release]);
  const counts = useMemo(() => {
    const n: Partial<Record<Status, number>> = {};
    for (const g of games) n[g.status] = (n[g.status] ?? 0) + 1;
    return n;
  }, [games]);
  const finished = games.filter((g) => g.finish).length;
  const worse = games.filter(isWorse).length;
  const faster = games.filter(isFaster).length;
  const used = STATUSES.filter((s) => counts[s]);

  const found = useMemo(() => {
    const key = plain(words);
    const fits = (g: Game) => !status ||
      (status === 'finished' ? !!g.finish : status === 'worse' ? isWorse(g) : status === 'faster' ? isFaster(g) : g.status === status);
    return games.filter((g) => fits(g) && (!region || soldIn(g, region)) && g.key.includes(key));
  }, [games, words, status, region]);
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
          Each game shows the releases it was played with. A robot plays it for 33 seconds (some only 17 with 0.2.5) in{' '}
          <Link to="https://ares-emu.net/">ares</Link>, an emulator of the N64, while lost pictures and gaps in the sound are
          counted. {GAMES.filter((g) => g.runs[0]?.version === VERSION).length} games in the list were played with version{' '}
          {VERSION}, the newest. Not every release plays every game, so the status is that of the last release that did.
        </p>
        <p className={styles.intro}>
          A game is marked <strong>slower</strong> when the same play loses at least 1% more pictures, or that many more gaps
          in the sound, than with any earlier release. It keeps the mark until a release plays it as well as before, and every release
          plays the marked games again. Slowdowns are repaired for all games at once, never with code for a single one.
        </p>
        <p className={styles.intro}>
          &ldquo;0.2.5 preview&rdquo; is a build from just before that release. &ldquo;Older version&rdquo; stands for a
          shorter test before 0.2.5, which didn&rsquo;t listen for gaps.
        </p>
        <p className={styles.intro}>
          A game is marked <strong>finished</strong> when it was played in ares from power-on to its last screen, with buttons
          only and no saved states. The mark names the version that did it. Such a run uses a test build of that version that
          presses the buttons itself, and it takes one way through the game, not all of them.
        </p>
        <p className={styles.intro}>
          Longer play of the other games, and gopher64, a second emulator of the N64, are still to come. No game has been tried
          on a real console.
        </p>
        <p className={styles.intro}>
          Where more than 5% of the pictures differ from Genesis Plus GX, another Genesis emulator, the notes say so. That
          can be a fault in either, or only a game that played out differently. What is missing for all games is under{' '}
          <Link to="/docs/known-gaps">known gaps</Link>.
        </p>

        <div className={styles.filters} role="group" aria-label="Filter by status">
          <button type="button" aria-pressed={!status} onClick={() => (setStatus(''), setPage(0))}>
            All <b>{games.length}</b>
          </button>
          {used.map((s) => (
            <button key={s} type="button" aria-pressed={status === s} onClick={() => (setStatus(status === s ? '' : s), setPage(0))}>
              <i className={styles[s]} />
              {STATUS[s].label} <b>{counts[s]}</b>
            </button>
          ))}
          {finished > 0 && (
            <button type="button" aria-pressed={status === 'finished'} onClick={() => (setStatus(status === 'finished' ? '' : 'finished'), setPage(0))}>
              Played to the end <b>{finished}</b>
            </button>
          )}
          {worse > 0 && (
            <button type="button" aria-pressed={status === 'worse'} onClick={() => (setStatus(status === 'worse' ? '' : 'worse'), setPage(0))}>
              Slower than before <b>{worse}</b>
            </button>
          )}
          {faster > 0 && (
            <button type="button" aria-pressed={status === 'faster'} onClick={() => (setStatus(status === 'faster' ? '' : 'faster'), setPage(0))}>
              Faster than before <b>{faster}</b>
            </button>
          )}
        </div>

        <details className={styles.legend}>
          <summary>What the statuses mean</summary>
          <dl>
            {used.map((s) => (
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
          <select
            aria-label="Release"
            value={release}
            onChange={(e) => (setRelease(e.target.value), setStatus(''), setPage(0))}>
            <option value="">All releases</option>
            {RELEASES.map((v) => (
              <option key={v} value={v}>
                Played with {v}
              </option>
            ))}
          </select>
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
                <th scope="col">Releases</th>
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
                    {g.finish && <span className={clsx(styles.change, styles.finished)}>Finished with {g.finish.version}</span>}
                    {g.change && <ChangeTag change={g.change} />}
                  </td>
                  <td>
                    <Releases game={g} />
                  </td>
                  <td>
                    {g.note}
                    {g.finish && (
                      <span className={styles.why}>
                        Played from power-on to the end in {g.finish.minutes} minutes: {count(g.finish.lost, 'lost picture', 'lost pictures')},{' '}
                        {count(g.finish.gaps, 'gap', 'gaps')} in the sound
                      </span>
                    )}
                    {g.change && <span className={styles.why}>Against {g.change.than}: {g.change.note}</span>}
                  </td>
                </tr>
              ))}
            </tbody>
          </table>
        ) : (
          <p className={styles.none}>
            No game matches.{' '}
            <button type="button" onClick={() => (setWords(''), setStatus(''), setRelease(''), setRegion(''), setPage(0))}>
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
