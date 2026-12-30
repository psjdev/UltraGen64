#!/bin/bash
# again.sh: after functions have grown or shrunk, puts them back to the places the search found (places.txt)
cd "$(dirname "$0")/../.."; U=$(mktemp)
tools/mk.sh ultragen64.z64 && tools/places/units.py build/ultragen64.map > $U && tools/places/layout.py tools/places/places.txt $U > $U.hot && cp $U.hot src/hot.txt && tools/mk.sh ultragen64.z64 || exit 1
tools/places/units.py build/ultragen64.map | awk '
    NR == FNR { place[$1] = $2; visits[$1] = $5; next }
    $1 in place && visits[$1] >= 8000 { n++; h = 0; s = substr($2, 5); for (i = 1; i <= length(s); i++) h = h * 16 + index("0123456789abcdef", substr(s, i, 1)) - 1; if (int(h / 32) % 512 != place[$1]) off++ }
    END { print n " functions, " off + 0 " of them not at their place" }' tools/places/places.txt -
rm -f $U $U.hot
