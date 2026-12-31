#!/bin/bash
# no_games.sh: no cartridge images in the repository, apart from our own test programs
cd "$(dirname "$0")/.." || exit 1; bad=0
while IFS= read -r -d '' f; do
    [ "$f" = bench/bench.bin ] || [ "$f" = tests/sprites/marks.bin ] || [ "$f" = tests/sprites/waits.bin ] || [ "$f" = tests/sprites/polls.bin ] || [ "$f" = tests/sprites/empty.bin ] || [ "$f" = tests/sprites/zero.bin ] || [ "$f" = tests/sprites/split.bin ] || [ "$f" = tests/sprites/clear.bin ] || [ "$f" = tests/sprites/banks.bin ] && continue
    if [ "$(tail -c +257 "$f" | head -c 4 | tr -d '\0')" = SEGA ] || [ "$(head -c 4 "$f" | od -An -tx1 | tr -d ' \n')" = 80371240 ]; then echo "looks like a game: $f"; bad=1; fi
    [ "$(stat -c %s "$f")" -gt 500000 ] && { echo "too large: $f"; bad=1; }
done < <(git ls-files -z)
exit $bad
