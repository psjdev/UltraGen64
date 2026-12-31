#!/bin/bash
# build.sh: the page build/live/live.html, which runs the ultragen64.z64 that was built last. Needs Emscripten (em++, 7.0.5 works)
# and git; ARES can name a copy of ares' source at the commit below, else it is fetched.
set -e; cd "$(dirname "$0")/../.."; H=$PWD/tools/live; B=$PWD/build/live; N64_INST=${N64_INST:-/opt/libdragon}; mkdir -p "$B"
[ -f ultragen64.z64 ] && [ -f build/ultragen64.map ] || { echo "Build ultragen64.z64 first (make ultragen64.z64)."; exit 1; }
ARES=${ARES:-$B/ares}; COMMIT=99a40a48677075c4b6b120ef69c656fe48fbed98
[ -d "$ARES" ] || { git init -q "$ARES"; git -C "$ARES" fetch -q --depth 1 https://github.com/ares-emulator/ares.git $COMMIT; git -C "$ARES" checkout -q FETCH_HEAD; }
[ "$(git -C "$ARES" diff --full-index | git hash-object --stdin)" = "$(git hash-object "$H/ares.patch")" ] || { git -C "$ARES" diff --quiet || { echo "$ARES has other changes in it."; exit 1; }; git -C "$ARES" apply "$H/ares.patch"; }
F="-I$H/core -std=c++20 -O3 -msimd128 -msse4.2 -fwasm-exceptions -DPROFILE_PERFORMANCE -DCORE_N64 -DLIVE -DSLJIT_CONFIG_UNSUPPORTED=1 -I$ARES -I$ARES/ares -I$ARES/nall -I$ARES/thirdparty -I$ARES/libco -Wno-everything"
jobs=(); for f in ares_all n64_all live; do em++ $F -c "$H/core/$f.cpp" -o "$B/$f.o" & jobs+=($!); done; for j in ${jobs[@]}; do wait $j; done
em++ -O3 -msimd128 -fwasm-exceptions "$B"/{ares_all,n64_all,live}.o -o "$B/live.js" -sMODULARIZE -sEXPORT_NAME=Ares -sENVIRONMENT=worker,node -sALLOW_MEMORY_GROWTH -sINITIAL_MEMORY=256MB -sSTACK_SIZE=1MB \
    -sINCOMING_MODULE_JS_API=wasmBinary,print,printErr,locateFile -sEXPORTED_FUNCTIONS=_malloc,_free -sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAPU32,HEAPF32,UTF8ToString
python3 "$H/symbols.py" "$N64_INST/bin/mips64-elf-nm" build/ultragen64.elf build/ultragen64.map > "$B/symbols.json"
python3 "$H/page.py" "$B" ultragen64.z64 "$B/symbols.json" bench/bench.bin "$B/live.html"
