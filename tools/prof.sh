#!/bin/bash
# prof.sh GAME.bin FROM TO [DISPLAY] [N]: where the CPU's time goes between two frames, by function, as counted by the
# test emulator (it needs the changes in tools/ares.patch)
cd "$(dirname "$0")/.."; D=${4:-41}; T=$(mktemp -d)
[ "$NOBUILD" ] || tools/mk.sh genprof.z64 || exit 1
python3 tools/pack.py genprof.z64 "$1" $T/g.z64 && N64_PROF=$T/p N64_PROF_FROM=$2 N64_PROF_TO=$3 tools/emu.sh $T/g.z64 100 $D > $T/log
${N64_INST:-/opt/libdragon}/bin/mips64-elf-nm -n build/genprof.elf > $T/nm
grep -a "^frame\|^part" $T/log | tail -1
python3 -I - $T/nm $T/p $(($3-$2)) ${5:-28} <<'P'
import sys,bisect,collections
nm=[l.split() for l in open(sys.argv[1])]; nm=[(int(a[0],16)&0xffffffff,a[2]) for a in nm if len(a)==3 and a[1] in 'tTwW']; k=[a for a,_ in nm]; end=nm[-1][0]+4096
c=collections.Counter(); n=int(sys.argv[3])
for l in open(sys.argv[2]):
    a,t=l.split(); a=int(a,16); c['(translated code)' if a>end else nm[bisect.bisect(k,a)-1][1] if a>=k[0] else '(vectors)']+=int(t)
tot=sum(c.values()); print(f'{tot/n/1000:8.0f}k a frame')
for f,t in c.most_common(int(sys.argv[4])): print(f'{t/n/1000:8.1f}k {100*t/tot:5.1f}%  {f}')
P
rm -r $T
