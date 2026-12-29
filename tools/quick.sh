#!/bin/bash
# quick.sh OUT.bin [FRAMES [PART]]: the test game with short parts (12 pictures each), or one part alone
cd "$(dirname "$0")/../bench"; T=$(mktemp -d); cp -r . $T/b; make -C $T/b clean >/dev/null; make -C $T/b X="-DFRAMES=${2:-12} -DTITLE=4 ${3:+-DONLY=$3}" 2>&1 | grep -i "error:\|warning:\|\*\*\*"; cp $T/b/bench.bin "$1"; rm -r $T
