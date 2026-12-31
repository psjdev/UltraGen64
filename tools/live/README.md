# UltraGen64 live

A page that runs `ultragen64.z64` with a game in the browser and shows what the N64's processor does meanwhile:

- 68000 and Z80 instructions beside the N64 instructions made from them, with cycles, runs and cache misses of each
- the hottest and the coldest code, both translated code and the emulator's own functions
- all 512 places of the code cache and of the data cache: what is in them, hits, misses, and who throws out whom
- each frame's time by kind of work, dropped frames, and every stretch of code as it is translated, with what that cost
- slow motion, and steps to the next frame, cache miss or dropped frame

It is live: the N64 is [ares](https://github.com/ares-emulator/ares), compiled to WebAssembly and changed to note every cache access.

    make ultragen64.z64
    tools/live/build.sh          # needs Emscripten; makes build/live/live.html, one file that needs no server
    node tools/live/test.cjs     # the 68000 and Z80 instruction texts against GNU's assemblers

GENBENCH60 is built in. A game file is opened from the computer and stays there.

| File | |
|---|---|
| `core/`, `ares.patch` | ares without its window, and what it notes (`live.hpp`) |
| `web/worker.js` | runs it and sums up what was noted, by function, stretch and place in the cache |
| `web/page.js`, `index.html`, `page.css` | the page |
| `web/dis.js` | 68000 and Z80 instructions as text |
| `symbols.py`, `page.py` | the emulator's functions and variables from the linker; all of it into one file |

What to keep in mind: a code miss costs 48 cycles and a data miss 40 here, always, while on a console it depends on what else uses the memory.
Compared with the desktop ares the cycles of each function agree within a few percent, and code cache misses within about 10%. The Z80's translator
doesn't note which N64 instruction belongs to which Z80 instruction, so those two only stand side by side. The RSP's programs run but aren't shown.
