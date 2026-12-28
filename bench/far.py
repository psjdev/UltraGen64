# The landscape behind everything, 512 x 224: clouds, mountains, wood, lake. Bands that move at their own speed meet in plain rows.
import numpy as np
from paint import *
PAL=[(96,160,255),(255,255,255),(224,224,255),(160,192,255),(64,64,160),(96,96,192),(128,160,224),(0,64,96),(0,96,96),(32,128,96),(64,160,64),(160,224,96),(0,64,160),(32,128,224),(96,192,255),(192,255,255)]
CLOUDS,HILLS,WOOD,LAKE=0,72,136,168      # first rows
def far():
    rng=np.random.default_rng(11); W=256; g=np.zeros((224,512),int)
    m,hh=terrain(rng,W,76,[(30,60,46,58),(92,95,38,46),(150,50,50,66),(214,90,44,52),(250,120,30,40)],depth=150,tilt=.12); far_=np.zeros((76,W),int); s=~np.isnan(m); v=np.nan_to_num(m)
    hz=np.clip((np.arange(76)[:,None]-44)/30,0,1); far_[s]=ramp(np.clip(v*1.15-.08,0,.999)*(1-hz)+hz*.9,[4,4,5,6],dith=.35)[s]
    snow=s&(hh+3*np.sin(np.arange(W)*.9)[None]>33); far_[snow]=ramp(np.clip(v*1.3,0,.999),[5,3,2,1],dith=.3)[snow]; far_[66:]=6
    g[HILLS-8:HILLS+68]=np.tile(far_,(1,2))
    # wood: rows of round trees and firs, 128 wide
    w=np.zeros((224,128),int); r=np.random.default_rng(5)
    for row,(y,n,sz,cols) in enumerate(((140,17,7,[7,8,8,9]),(150,13,9,[7,8,9,9,10]),(161,10,11,[7,8,9,10,10,11]))):
        w[y+2:168]=cols[0]; xs=(np.arange(n)+.5+r.uniform(-.25,.25,n))*128/n
        for i in r.permutation(n):
            x=xs[i]; k=sz*r.uniform(.8,1.1)
            if (i*7+row)%3==0:     # fir
                for t in range(4): 
                    yy,xx=np.mgrid[0:224,0:128]; dx=(xx-x+64)%128-64; ty=y-k*1.15+t*k*.5; hgt=k*.8; wd=(yy-ty)/hgt*(k*.35+t*k*.13); q=(yy>=ty)&(yy<ty+hgt)&(abs(dx)<wd); w[q]=ramp(np.clip(.62-dx/(2*k)*1.3-(yy-ty)/hgt*.35,0,.999),cols,dith=.3)[q]
            else: clump(w,r,[(x,y+k*.35,k*.75),(x-k*.4,y+k*.05,k*.55),(x+k*.42,y+k*.1,k*.5),(x,y-k*.35,k*.55)],cols,y0=168)
    w[165:168]=7; w[166]=np.where(np.arange(128)%7<4,8,7); g[136:168]=np.where(np.tile(w,(1,4))>0,np.tile(w,(1,4)),6)[136:168]
    # lake: mirrored wood, then glints that grow towards the eye
    t=np.zeros((56,128),int); t[:]=13; r=np.random.default_rng(3)
    for y in range(56):
        p=y/55; t[y]=np.where(r.random(128)<.0,14,13)
        if y<16: ref=w[167-min(int(y*1.7),31)]; t[y]=np.where((np.roll(ref,int(2*np.sin(y*1.9)))>0)&(((y*3)%5)>0),12,13)
        n=int(3+3*(1-p)); L=int(5+20*p); Q=max(2,int(1+3*p))
        if y%Q==0 or p<.25:
            for _ in range(n): x=r.integers(0,128); c=r.choice([14,14,15 if p>.1 else 14,12]); l=int(L*r.uniform(.4,1)); t[y][(x+np.arange(l))%128]=c
    t[0]=15; t[1]=14; g[168:]=np.tile(t,(1,4))
    # clouds: three shapes, set down on the 8 dot grid
    A,B,C=cloud(96,40,1),cloud(64,28,4),cloud(40,16,9); pad=lambda a: np.pad(a,((0,-a.shape[0]%8),(0,-a.shape[1]%8)))
    for a,x,y in((A,24,16),(B,168,32),(C,136,8),(B,256,16),(A,328,24),(C,232,48),(C,448,16),(B,440,40),(C,296,8)): a=pad(a); h,wd=a.shape; q=g[y:y+h,x:x+wd]; q[a>0]=a[a>0]
    return g
if __name__=='__main__':
    import sys; from PIL import Image; g=far(); t={g[y:y+8,x:x+8].tobytes() for y in range(0,224,8) for x in range(0,512,8)}; print(len(t)); im=Image.fromarray(np.array(PAL,'u1')[g]); im.resize((1536,672),0).save(sys.argv[1])
