import React, {type ReactNode, useId} from 'react';

// UltraGen64 in letters made of three parallel lines. Each letter is the middle of its stroke; the lines come from
// drawing it wide, cutting out a narrower one, and drawing a thin one in the gap.
const SEGA = ['#2f6bff', '#8cc4ff'];
const letters: {d: string; w: number; ink: string[]}[] = [
  {w: 85, ink: SEGA, d: 'M15 0V62A23 23 0 0 0 38 85H47A23 23 0 0 0 70 62V0'},
  {w: 72, ink: SEGA, d: 'M15 0V62A23 23 0 0 0 38 85H72'},
  {w: 82, ink: SEGA, d: 'M0 15H82M41 15V100'},
  {w: 85, ink: SEGA, d: 'M15 100V15H50A20 20 0 0 1 50 55H15M44 55L76 110'},
  {w: 85, ink: SEGA, d: 'M15 100V38A23 23 0 0 1 38 15H47A23 23 0 0 1 70 38V100M15 62H70'},
  {w: 85, ink: SEGA, d: 'M82 15H38A23 23 0 0 0 15 38V62A23 23 0 0 0 38 85H70V52H42'},
  {w: 76, ink: SEGA, d: 'M76 15H38A23 23 0 0 0 15 38V62A23 23 0 0 0 38 85H76M15 50H70'},
  {w: 85, ink: SEGA, d: 'M15 100V38A23 23 0 0 1 38 15H47A23 23 0 0 1 70 38V100'},
  {w: 85, ink: ['#e8202a', '#ffc21a'], d: 'M78 15H38A23 23 0 0 0 15 38V62A23 23 0 0 0 38 85H52.5A17.5 17.5 0 0 0 52.5 50H15'},
  {w: 88, ink: ['#1f9d4d', '#ffc21a'], d: 'M15 0V45A17 17 0 0 0 32 62H88M62 28V100'},
];
const GAP = 9;

export default function Wordmark({className}: {className?: string}): ReactNode {
  const id = useId();
  let x = 0;
  const placed = letters.map((l) => {
    const at = x;
    x += l.w + GAP;
    return {...l, at};
  });
  return (
    <svg className={className} viewBox={`0 0 ${x - GAP} 100`} role="img" aria-label="UltraGen64" fill="none">
      {placed.map((l, i) => (
        <g key={i} transform={`translate(${l.at})`}>
          <mask id={`${id}${i}`} maskUnits="userSpaceOnUse" x="0" y="0" width={l.w} height="100">
            <path d={l.d} stroke="#fff" strokeWidth="30" />
            <path d={l.d} stroke="#000" strokeWidth="17" />
          </mask>
          <rect width={l.w} height="100" fill={l.ink[0]} mask={`url(#${id}${i})`} />
          <svg width={l.w} height="100">
            <path d={l.d} stroke={l.ink[1]} strokeWidth="6" />
          </svg>
        </g>
      ))}
    </svg>
  );
}
