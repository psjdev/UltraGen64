#!/bin/bash
# release.sh: that tools/release.py lets a complete version through and refuses all others. With a small stand-in for the emulator, so
# that it needs neither libdragon nor games.
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; bad=0; export N64_INST=$T/none GITHUB_OUTPUT=$T/output; unset GITHUB_ACTIONS
cd "$(dirname "$0")/.." || exit 1
mkdir -p $T/r/{src,tools,bench} $T/games $T/none/bin; cp tools/release.py tools/pack.py $T/r/tools; cp .gitignore $T/r; cd $T/r
printf '#!/bin/sh\necho test compiler\n' > $T/none/bin/mips64-elf-gcc; chmod +x $T/none/bin/mips64-elf-gcc
printf '%%.z64: src/main.c\n\t(echo $@ $(RELEASE); cat $<) > $@\n' > Makefile; echo one > src/main.c; echo game > bench/bench.bin
git init -q -b main; git config user.name test; git config user.email test@example.com; git config commit.gpgsign false; git config tag.gpgsign false
commit() { git add -A; git commit -qm "$1"; }
sed -i "s/^BEFORE = .*/BEFORE = 'v0.2.4', 'HEAD~99'/" tools/release.py; commit "First"; sed -i "s/HEAD~99/$(git rev-parse HEAD)/" tools/release.py; commit "Before"

for i in $(seq 905); do : > "$T/games/Game $i.bin"; done; : > "$T/games/Add-on.bin"
table() {     # table VERSION [DIGITS]: every game played with it, one that isn't
    local g=$(sum $1 genprof $2) u=$(sum $1 ultragen64 $2)
    printf 'file\tn64\tn64_dropped\tn64_note\tgenprof.z64\tultragen64.z64\tgopher64\n'; for i in $(seq 904); do printf 'Game %d.bin\tfull\t0\t\t%s\t%s\n' $i $g $u; done
    printf 'Game 905.bin\tdrops\t3\t\t%s\t%s\t%s\nAdd-on.bin\tnone\t\tneeds an add-on\t\t\n' $g $u $u; }
yes() { local n=$1; shift; "$@" > $T/log 2>&1 && echo "ok: $n" || { echo "WRONG, refused: $n"; cat $T/log; bad=1; }; }
no() { local n=$1 why=$2; shift 2; if "$@" > $T/log 2>&1; then echo "WRONG, let through: $n"; bad=1; elif grep -q "NO RELEASE.*$why" $T/log; then echo "ok, refused: $n"
    else echo "WRONG, refused for another reason: $n"; cat $T/log; bad=1; fi; }
R="python3 tools/release.py"; check="$R check $T/out/files"; sum() { sha256sum build/$1/$2.z64 | cut -c1-${3:-16}; }

yes "nothing to release" $check; grep -qx 'version=' $T/output || { echo "WRONG: names a version"; bad=1; }
no "a version that is none" "is no version" $R rom 0.2.5; no "a version too long for the ROM" "is no version" $R rom v0.2.5-abcdefghijklmnopq.1
no "a number from before the releases" "not above v0.2.4" $R rom v0.2.4
echo two > src/main.c; no "changes that are not committed" "not committed" $R rom v0.2.5; commit "Second"
git tag v0.2.9; git tag v0.2.10; no "a number below, sorted as numbers" "not above v0.2.10" $R rom v0.2.10; git tag -d v0.2.9 v0.2.10 > /dev/null
yes "ROMs of a version" $R rom v0.2.5; commit "Candidate"
grep -q "^ultragen64.z64 v0.2.5$" build/v0.2.5/ultragen64.z64 || { echo "WRONG: the ROM doesn't hold its version"; bad=1; }
no "before the library has run" "no games have been played" $check
table v0.2.5 > $T/all; rec="$R record v0.2.5 $T/table $T/games"; t=$'\t'
other() { sed "s/^Game 7.bin.*/$1/" $T/all > $T/table; }; g=$(sum v0.2.5 genprof); u=$(sum v0.2.5 ultragen64); x=0123456789abcdef
grep -v "^Game 7.bin" $T/all > $T/table; no "a game without a row" "not complete, 1 " $rec
(cat $T/all; grep "^Game 7.bin" $T/all) > $T/table; no "a game with two rows" "not complete, 1 " $rec
(cat $T/all; grep "^Game 7.bin" $T/all | sed s/7/4711/) > $T/table; no "a row without a game" "not complete, 1 " $rec
other "Game 7.bin${t}full$t$t$t$x$t$u"; no "a game played with another genprof.z64" "not complete, 1 " $rec
other "Game 7.bin${t}full$t$t$t$g$t$x"; no "a game played with another ultragen64.z64" "not complete, 1 " $rec
other "Game 7.bin${t}full$t$t$t$g$t"; no "a game that doesn't name its ROMs" "not complete, 1 " $rec
other "Game 7.bin${t}full$t$t$t${g:0:4}$t$u"; no "too few digits" "not complete, 1 " $rec
other "Game 7.bin${t}full$t$t$t$g$t$u$t$x"; no "another ROM in gopher64" "not complete, 1 " $rec
other "Game 7.bin${t}ful$t$t$t$g$t$u"; no "a result that is none" "not complete, 1 " $rec
other "Game 7.bin"; no "a row that was cut off" "not complete, 1 " $rec
sed "s/needs an add-on//" $T/all > $T/table; no "a game left out without a reason" "not complete, 1 " $rec
sed "s/${t}full$t.*/${t}none$t${t}no time$t$t/" $T/all > $T/table; no "most games left out" "only 1 games" $rec
cut -f1-5 $T/all > $T/table; no "a table without the ROM's sum" "no column ultragen64.z64" $rec
: > $T/table; no "an empty table" "no column" $rec
cut -f1-6 $T/all > $T/table; yes "a run without gopher64" $rec; grep -q '"gopher64": 0' releases/v0.2.5.json || { echo "WRONG: counts gopher64"; bad=1; }; git checkout -q releases
mkdir $T/few; cp $T/games/Game\ [1-9].bin $T/few; grep "^file\|^Game [1-9].bin" $T/all > $T/table; no "a few games only" "only 9 games" $R record v0.2.5 $T/table $T/few
sed "/^Game [1-9]\?[0-9].bin\|^Game 10[0-2].bin\|^file/!s/${t}.*/${t}none$t${t}not in this run$t$t/" $T/all > $T/table; yes "about a hundred games" $rec
grep -q '"full": 102' releases/v0.2.5.json || { echo "WRONG: counts other games"; bad=1; }; git checkout -q releases
no "after runs that were refused" "no games have been played" $check
sed "s/\t$g/\t${g^^}/; s/drops/ drops /; 1s/^/\xef\xbb\xbf/" $T/all > $T/table; yes "a complete run, with spaces and capitals" $rec; commit "Library"
no "no notes" "the notes, is missing" $check
: > releases/v0.2.5.md; no "empty notes" "the notes, is missing" $check
printf 'New: a test.\n' > releases/v0.2.5.md; commit "Notes"; cp -r . $T/ready
: > $T/output; yes "all there" $check; grep -qx 'version=v0.2.5' $T/output || { echo "WRONG: names another version"; bad=1; }
[ "$(cd $T/out/files; ls | tr '\n' ' ')" = "SHA256SUMS genbench60-n64.z64 genbench60.bin pack.py ultragen64.z64 " ] || { echo "WRONG: other files"; ls $T/out/files; bad=1; }
(cd $T/out/files; sha256sum --quiet -c SHA256SUMS) || bad=1
for l in "New: a test." "| no picture lost, no gap in the sound | 904 |" "| pictures lost or gaps in the sound | 1 |" "| not played: needs an add-on | 1 |"; do grep -qxF "$l" $T/out/files.md || { echo "WRONG, not in the text: $l"; cat $T/out/files.md; bad=1; }; done
grep -q "not on a real console. 1 of the games were played in gopher64 too. The run" $T/out/files.md || { echo "WRONG about gopher64"; cat $T/out/files.md; bad=1; }
changes() { [ "$(grep '^- \|^## All' $T/out/files.md)" = "$1" ] || { echo "WRONG changes, not $1:"; cat $T/out/files.md; bad=1; }; }
changes "## All changes since v0.2.4
- Second
- Before"
for f in genprof.z64 ultragen64.z64 genbench60-n64.z64; do sed -i "s/\($f\": \"\)...../\100000/" releases/v0.2.5.json; no "another $f" "$f: not the ROM" $check; git checkout -q releases; done
git tag v0.2.6; no "a number below one that is out" "not above v0.2.6" $check; git tag -d v0.2.6 > /dev/null
cp releases/v0.2.5.json $T/json; yes "ROMs once more" $R rom v0.2.5; no "ROMs built again after the run" "no games have been played" $check; cp $T/json releases/v0.2.5.json

echo three > src/main.c; commit "Third (#3)"; no "the emulator changed after the run" "not the ROM that the games" $check
rm -rf $T/r/* && cp -r $T/ready/. $T/r && git checkout -q . && git clean -fdq
echo other > bench/bench.bin; commit "Test game"; no "the test game changed after the run" "genbench60-n64.z64: not the ROM" $check
git reset -q --hard HEAD~; printf '# more\n' >> .gitignore; commit "Not in the ROM"; yes "something else changed after the run" $check
git tag v0.2.5; yes "nothing to do once it is out" $check
no "the same number again" "not above v0.2.5" $R rom v0.2.5; no "a number below" "not above v0.2.5" $R rom v0.2.5-beta.1
echo four > src/main.c; commit "Fourth (#4)"
for v in v0.3.0-beta.1 v0.3.0; do     # the version after a pre-release has all changes since the last one that wasn't
    yes "the next one, $v" $R rom $v; printf 'More.\n' > releases/$v.md; table $v 64 > $T/table; yes "its run" $R record $v $T/table $T/games
    commit "Release $v"; yes "all there again" $check; changes "## All changes since v0.2.5
- Fourth (#4)"; git tag $v; done
yes "a big one" $R rom v1.0.0; sum() { sha256sum build/$1/$2.z64 | cut -c1-16; }; g=$(sum v1.0.0 genprof); u=$(sum v1.0.0 ultragen64); table v1.0.0 > $T/table
sed -i "/^Game [1-9]\?[0-9].bin\|^Game 10[0-2].bin\|^file/!s/${t}.*/${t}none$t${t}not in this run$t$t/" $T/table; no "a big one with a hundred games" "v1.0.0 needs at least 900" $R record v1.0.0 $T/table $T/games
table v1.0.0 > $T/table; yes "a big one with all games" $R record v1.0.0 $T/table $T/games; rm releases/v1.0.0.json
touch releases/v0.3.{1,2}.md; no "two versions at once" "more than one version" $check
[ $bad = 0 ] && echo "releases: all as it should be"; exit $bad
