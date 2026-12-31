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
  clean: {label: 'No issues found', means: 'no dropped frames and no audio dropouts in a 33-second test'},
  small: {label: 'Minor issues', means: 'fewer than 1% of the frames dropped (up to 19 of about 2,000), or audio dropouts, in that test'},
  problems: {label: 'Major issues', means: '1% of the frames or more dropped, or crackling audio, lag or a crash when played by hand'},
  starts: {label: 'Boots', means: 'ran for 15 seconds in an older version; audio, speed and longer play have not been checked yet'},
  fails: {label: "Doesn't run", means: 'freezes or stays on a blank screen'},
  no: {label: 'Not supported', means: 'needs an add-on or a cartridge chip that UltraGen64 does not emulate'},
  untested: {label: 'Untested', means: 'not tried yet, or only with a bad or modified dump'},
};

const plain = (s: string) =>
  s
    .toLowerCase()
    .normalize('NFD')
    .replace(/[^a-z0-9]+/g, '');

// the same limits as in the list itself: 1% of 60 frames per second
const judge = (seconds: number, lost: number, gaps: number): Status =>
  !seconds ? 'fails' : lost >= seconds * 0.6 ? 'problems' : lost + gaps ? 'small' : 'clean';

const count = (n: number, one: string, many: string) => `${n} ${n === 1 ? one : many}`;

const tell = (r: Run) =>
  r.seconds ? `${count(r.lost, 'dropped frame', 'dropped frames')}, ${count(r.gaps, 'audio dropout', 'audio dropouts')} in ${r.seconds} seconds` : "didn't run";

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
          <strong>UltraGen64 is in development, and no game counts as ready yet.</strong> This list covers {GAMES.length}{' '}
          Genesis and Mega Drive games. Even &ldquo;No issues found&rdquo; only means that a short automated test went well.
        </p>
        <p className={styles.intro}>
          For each release, a script plays a selection of games for 33 seconds each (some for only 17 seconds with 0.2.5) in{' '}
          <Link to="https://ares-emu.net/">ares</Link>, an N64 emulator, and counts dropped frames and audio dropouts. The
          newest release, {VERSION}, was tested with {GAMES.filter((g) => g.runs[0]?.version === VERSION).length} of the games
          in this list. A game&rsquo;s status comes from the last release it was tested with.
        </p>
        <p className={styles.intro}>
          <strong>Slower</strong> means that the same test drops at least 1% more frames than with an earlier release, or has
          that many more audio dropouts. Games marked slower are tested again with every release, and keep the mark until they
          run as well as before. Slowdowns are fixed in the emulator itself, never with code for a single game.
        </p>
        <p className={styles.intro}>
          <strong>Finished</strong> means that the game was played in ares from power-on to its last screen, using only button
          input and no save states. The tag names the version that was used. These runs use a test build of that version that
          plays back the input, and they cover one route through the game, not everything in it.
        </p>
        <p className={styles.intro}>
          &ldquo;0.2.5 preview&rdquo; is a build from shortly before that release. &ldquo;Older version&rdquo; is a shorter test
          from before 0.2.5 that did not count audio dropouts. The notes also say when more than 5% of the frames differ from
          Genesis Plus GX, another Genesis emulator. That can be a bug in either emulator, or the game simply played out
          differently.
        </p>
        <p className={styles.intro}>
          Longer play of the other games and tests in gopher64, a second N64 emulator, are still to come. Nothing has been
          tested on a real console. Problems that affect every game are listed under{' '}
          <Link to="/docs/known-gaps">known issues</Link>.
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
                Tested with {v}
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
                        Played from power-on to the end in {g.finish.minutes} minutes: {count(g.finish.lost, 'dropped frame', 'dropped frames')},{' '}
                        {count(g.finish.gaps, 'audio dropout', 'audio dropouts')}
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
