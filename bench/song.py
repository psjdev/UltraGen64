# The tune, as chip writes a frame at a time, and the drum samples; one 32 KB bank.
import numpy as np, struct
ev=[[] for _ in range(0)]
def fm(p,r,v): return bytes((p,r,v))
def ch(c): return (c//3,c%3)
def patch(c,alg,fb,ops,pan=0xc0):       # ops in register order 1 3 2 4: (mul/dt, tl, ar, dr, sr, sl/rr)
    p,k=ch(c); o=b''
    for i,(m,tl,ar,dr,sr,rr) in enumerate(ops):
        for b,v in((0x30,m),(0x40,tl),(0x50,ar),(0x60,dr),(0x70,sr),(0x80,rr)): o+=fm(p,b+i*4+k,v)
    return o+fm(p,0xb0+k,fb<<3|alg)+fm(p,0xb4+k,pan)
F=[644,682,723,766,811,859,910,965,1022,1083,1147,1215]
def note(c,n): p,k=ch(c); f=F[n%12]; o=n//12-1; return fm(p,0xa4+k,o<<3|f>>8)+fm(p,0xa0+k,f&255)
def key(c,on): return fm(0,0x28,(0xf0 if on else 0)|(c if c<3 else c+1))
bass=(4,5,[(1,28,31,12,4,0x28),(1,0,31,8,4,0x28),(0,36,31,10,2,0x28),(1,6,31,8,4,0x28)])
lead=(5,6,[(1,30,28,6,2,0x16),(1,14,24,5,1,0x17),(2,16,24,5,1,0x17),(1,14,24,5,1,0x17)])
pad=(4,3,[(2,40,18,4,0,0x15),(1,22,16,3,0,0x16),(1,42,18,4,0,0x15),(2,24,16,3,0,0x16)])
STEP=7; BARS=8; N=STEP*16*BARS; fr=[b'' for _ in range(N)]
fr[0]+=fm(0,0x22,0x0b)+fm(0,0x27,0)+fm(0,0x2b,0x80)+patch(0,*bass)+patch(1,*lead)+patch(2,*pad,0x92)+patch(3,*pad,0x52)+patch(4,*pad,0xd2)
chords=[(45,57,60,64),(41,53,57,60),(36,55,60,64),(43,55,59,62)]*2
mel=[69,0,72,74,76,0,74,72, 69,0,72,69,65,0,0,0, 67,0,72,74,76,0,79,76, 74,0,71,72,74,0,0,0, 81,0,79,76,77,0,76,74, 72,0,69,72,77,0,76,0, 76,79,84,0,83,0,79,76, 74,0,76,71,67,0,0,0]
psgn=lambda n:int(3579545/32/(440*2**((n-69)/12)))
def ps(v): return bytes((2,0,v))
for b in range(BARS):
    root,*tri=chords[b]
    for s in range(16):
        f=(b*16+s)*STEP; o=b''
        if s%16==0:
            for c,n in zip((2,3,4),tri): o+=key(c,0)+note(c,n)+key(c,1)
        if s%2==0: o+=key(0,0)+note(0,root-12+(12 if s%8==6 else 0))+key(0,1)
        if s%2==0 and mel[b*8+s//2]: o+=key(1,0)+note(1,mel[b*8+s//2])+key(1,1)
        if s%4==0: o+=bytes((3,0,0 if s%8==0 else 1))
        a=psgn(tri[s%3]+12); o+=ps(0x80|a&15)+ps(a>>4)+ps(0x90|5); e=psgn(tri[(s+1)%3]+24); o+=ps(0xa0|e&15)+ps(e>>4)+ps(0xb0|9)
        o+=ps(0xe4)+ps(0xf0|(5 if s%4==2 else 9)); fr[f]+=o
        for k in range(1,STEP): fr[f+k]+=ps(0x90|min(15,5+k))+(ps(0xf0|min(15,(5 if s%4==2 else 9)+k*2)))
t=np.arange(int(13300*.16))/13300; rng=np.random.default_rng(1)
kick=np.sin(2*np.pi*(50*t+90*(1-np.exp(-t*28))/28*2.2))*np.exp(-t*16); t2=np.arange(int(13300*.15))/13300; sn=(rng.uniform(-1,1,len(t2))*.75+.4*np.sin(2*np.pi*190*t2))*np.exp(-t2*24)
S=[(128+np.clip(x,-1,1)*110).astype('u1').tobytes()+b'\x80' for x in(kick,sn)]
lst=b''.join(f+bytes([254]) for f in fr)+b'\xff'
at=2+4*len(S); tab=b''; body=b''
for x in S: tab+=struct.pack('<HH',0x8000+at+len(body),len(x)); body+=x
o=struct.pack('<H',0x8000+at+len(body))+tab+body+lst; print('song',len(o)); assert len(o)<=32768
open('build/song.bin','wb').write(o)
