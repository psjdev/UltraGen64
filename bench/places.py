# Lettering, the level, and the places of the effect tests: road, hall, city, fire.
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from paint import *
WORLD=[(0,0,0),(32,0,32),(64,32,32),(128,64,32),(192,96,32),(224,160,96),(0,64,64),(0,128,32),(64,192,32),(192,255,64),(64,64,128),(128,128,192),(192,224,255),(224,64,64),(255,192,32),(255,255,255)]
FONT=dict(zip("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:.-/!'+,>%=()#",(bytes.fromhex(x) for x in "1c3663637f6363 7e63637e63637e 1e33606060331e 7c66636363667c 7f60607e60607f 7f60607e606060 1f30606763331f 6363637f636363 7e18181818187e 0303030303633e 63666c787c6e67 6060606060607f 63777f7f6b6363 63737b7f6f6763 3e63636363633e 7e6363637e6060 3e6363636f663d 7e6363677c6e67 3c66603e03633e 7e181818181818 6363636363633e 636363773e1c08 63636b7f7f7763 63773e1c3e7763 6666663c181818 7f070e1c38707f 3e63676b73633e 0c1c0c0c0c0c3f 3e63071e3c707f 3f060c1e03633e 0e1e36667f0606 7e607e0303633e 1e30607e63633e 7f63060c181818 3e63633e63633e 3e63633f03063c 00181800181800 00000000001818 0000007e000000 03060c18306040 18181818180018 18183000000000 0018187e181800 00000000181830 30180c060c1830 62660c18306646 00007e007e0000 0c18303030180c 30180c0c0c1830 7f7f7f7f7f7f7f".split())))
def font():
    out=[]
    for c in range(32,128):
        a=np.zeros((8,8),bool); r=FONT.get(chr(c).upper())
        if r: a[:7,:7]=[[b>>(6-x)&1 for x in range(7)] for b in r]
        s=np.zeros_like(a); s[1:,1:]=a[:-1,:-1]; s[1:]|=a[:-1]; g=np.where(s,1,0); g[a]=15; g[4:][a[4:]]=12; out.append(g)
    return out
def logo():        # 288 x 40
    W,H=288,40; S=4; f=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf',36*S); m=[]
    for word,x0,x1 in(('GENBENCH',10,214),('60',220,282)):
        l,t,r,b=f.getbbox(word); im=Image.new('L',(r-l,b-t),0); ImageDraw.Draw(im).text((-l,-t),word,font=f,fill=255); im=im.resize(((x1-x0)*S,29*S)); c=Image.new('L',(W*S,H*S),0); c.paste(im,(x0*S,3*S))
        c=c.transform(c.size,Image.AFFINE,(1,.16,-3*S,0,1,0)); m.append(np.array(c.resize((W,H),Image.BOX))>120)
    g=np.zeros((H,W),int); yy=np.arange(H)[:,None]*np.ones((1,W)); al=m[0]|m[1]
    for d in range(5,0,-1): q=np.roll(al,(d,d//2),(0,1)); g[q]=10 if d>1 else 1
    big=np.zeros_like(al)
    for dy in range(-1,2):
        for dx in range(-1,2): big|=np.roll(al,(dy,dx),(0,1))
    g[big]=1; v=np.where(yy<17,(yy-3)/15*.8,.35+(yy-17)/17); cols=([15,12,11,10],[14,14,4,13])
    a=ramp(np.clip(np.where(yy<17,(yy-2)/22,(yy-17)/16*.9),0,.999),[15,15,12,11,10],dith=.5); b=ramp(np.clip(np.where(yy<17,(yy-2)/20,(yy-17)/15),0,.999),[15,14,14,5,4,13],dith=.5)
    g[m[0]]=a[m[0]]; g[m[1]]=b[m[1]]; q=al&~np.roll(al,1,0); g[q]=15; k=np.zeros_like(al); k[1:]=al[1:]&(g[1:]>0); shadow=(g==0)&(np.roll(g,(1,0),(0,1))==10); g[shadow]=1; return g
# ---- the level: what is where (as the game reads it), and the picture of it
BL=256
def level():
    rng=np.random.default_rng(7); L=np.zeros((BL,14),int); h=12; gap=0; kind={}; run=0
    for x in range(BL):
        if gap: gap-=1; run=0
        elif x>12 and x%19==0: gap=2; run=0
        elif x>12 and x%8==0: h=int(np.clip(h+rng.choice([-1,1]),10,12))
        if not gap: L[x,h]=1; L[x,h+1:]=2
        L[x,13 if gap else h]=0 if gap else 1
    top=lambda x: next((y for y in range(14) if L[x,y] in(1,2)),14)
    for x in range(14,BL-8,23):      # islands with coins
        y=min(top(i) for i in range(x+5,x+9))-5; L[x+5:x+9,y]=3; kind[x+5]=('isle',y)
    for x in range(20,BL-8,31):
        if not L[x:x+3,4:8].any(): L[x:x+3,5]=4; kind[x]=('slab',5)
    for x in range(20,BL-4,29):
        if top(x)==top(x+1)==top(x-1)==top(x-2)<13 and not L[x,3:9].any(): t=top(x); L[x,t-2:t]=5; kind[x]=('post',t)
    for x in range(30,BL-4,37):
        if top(x)==top(x+1)<13 and top(x-3)<13 and not L[x-1:x+2,top(x)-1].any(): L[x:x+2,top(x)-1]=6
    return L,kind
def level_picture(L,kind):
    rng=np.random.default_rng(4); W=BL*16; g=np.zeros((224,W),int); top=[next((y for y in range(14) if L[x,y] in(1,2)),14) for x in range(BL)]
    rock=rocks(rng,64,64,20,[2,3,3,4,5],2); xs=np.arange(64); drip=(9+2.5*np.sin(xs*2*np.pi/16)+2.*np.sin(xs*2*np.pi*7/64+1)+rng.integers(0,3,64)).astype(int); blade=np.where(rng.random(64)<.4,rng.integers(1,4,64),0)
    leaf=np.zeros((16,64),int); leaf[:]=7; clump(leaf,rng,[(x,y,r) for y,r in((13,5),(8,5),(3,5)) for x in range(0,64,6)],[6,7,8,8,9],dith=.2)
    # things that stand behind the ground
    def tree(x,base,big):
        k=1. if big else .75; h=int(74*k); t=g[:base]; yy=np.arange(base); r=np.random.default_rng(9 if big else 10)
        for y in range(base-h//2-6,base): w=int(4*k+max(0,(y-base+9))*.5); t[y,x-w-1:x+w+1]=1; t[y,x-w:x+w]=ramp(np.clip(1-(np.arange(2*w)[None]/(2*w)),0,.99),[2,3,4,5],dith=0)[0]
        bl=[(0,-60,19),(-16,-50,15),(17,-49,15),(-9,-68,13),(10,-70,12),(-24,-42,10),(25,-40,10),(0,-44,16),(-12,-40,11),(13,-39,11),(-5,-58,12),(8,-60,11),(-17,-54,8),(18,-54,8),(0,-74,8)]
        c=np.zeros((112,96),int); clump(c,r,[(48+a*k,104+b*k,q*k) for a,b,q in bl],[6,6,7,7,8,8,9],wrap=False,bumps=.3,dith=.3); o=c>0; e=np.zeros_like(o)
        for ax,s in((0,1),(0,-1),(1,1),(1,-1)): e|=np.roll(o,s,ax)
        c[e&~o]=1; y0=base-104; q=g[max(0,y0):y0+112,x-48:x+48]; c=c[max(0,-y0):][:q.shape[0]]; q[c>0]=c[c>0]
    def stamp(a,x,base): h,w=a.shape; q=g[base-h:base,x:x+w]; q[a>0]=a[a>0]
    def bush():
        c=np.zeros((24,48),int); r=np.random.default_rng(3); clump(c,r,[(24,14,10),(12,17,8),(36,17,8),(24,20,9),(17,20,7),(31,20,7)],[6,7,7,8,8,9],wrap=False,bumps=.3); o=c>0; e=np.zeros_like(o)
        for ax,s in((0,1),(0,-1),(1,1),(1,-1)): e|=np.roll(o,s,ax)
        c[e&~o]=1; c[0]=0
        for x,y in((14,14),(24,9),(33,15),(21,18)): c[y:y+2,x:x+2]=13; c[y,x]=15
        return c
    def flower(col):
        c=np.zeros((16,16),int); c[6:16,7]=7; c[6:16,8]=6; c[12,4:7]=8; c[11,3:5]=8; c[13,9:12]=8; c[12,11:13]=8
        for x,y in((7,2),(4,5),(10,5),(7,8)): c[y-1:y+2,x-1:x+3]=col; c[y-1,x]=15
        c[4:7,6:10]=14; c[4,6:8]=15; return c
    flat=lambda x,n: all(top[x+i]==top[x]<13 for i in range(n)) and not L[x:x+n,top[x]-1].any()
    r=np.random.default_rng(21); x=2
    while x<BL-8:
        u=r.random()
        if u<.28 and flat(x-1,4) and top[x]>=11: tree(x*16+16,top[x]*16+2,True); x+=5
        elif u<.5 and flat(x,3): stamp(bush(),x*16,top[x]*16+2); x+=3
        elif u<.8 and flat(x,1): stamp(flower(13 if r.random()<.6 else 11),x*16,top[x]*16+1); x+=1
        else: x+=1
    # ground
    for x in range(BL):
        t=top[x]*16
        if t>=224: continue
        X=np.arange(16)+x*16; e=rock[np.arange(t,224)%64][:,X%64]; g[t:224,X]=e
        for i in range(16):
            d=drip[X[i]%64]; g[t:t+d,X[i]]=leaf[:d,X[i]%64]; g[t+d,X[i]]=6; g[t+d+1,X[i]]=1; g[t,X[i]]=9; b=blade[X[i]%64]
            if b: g[t-b:t,X[i]]=8; g[t-b,X[i]]=9
        for side,nx in((0,x-1),(1,x+1)):
            if 0<=nx<BL and top[nx]*16>t:
                y1=min(224,top[nx]*16); a=slice(t+3,y1); c=X[0] if side==0 else X[15]; s=1 if side==0 else -1; g[a,c]=1; g[t+14:y1,c+s]=5 if side==0 else 2; g[t:t+3,c]=np.where(g[t:t+3,c]>0,1,0); g[t,c]=0
    for x,(k,y) in kind.items():
        if k=='isle':
            c=np.zeros((40,64),int); yy,xx=np.mgrid[0:40,0:64]; m=(yy<12+24*np.sqrt(np.clip(1-((xx-31.5)/32)**2,0,1))+2*np.sin(xx*1.1))&(yy>1); c[m]=rock[:40,:64][m]; ed=m&~(np.roll(m,1,1)&np.roll(m,-1,1)&np.roll(m,-1,0)); c[ed]=1
            c[-1]=0
            for i in range(64): d=drip[i]; c[0:d,i]=leaf[:d,i]; c[d,i]=6; c[d+1,i]=1 if d+1<40 else 0; c[0,i]=9
            c[:,0]=np.where(c[:,0]>0,1,0); c[:,63]=np.where(c[:,63]>0,1,0); c[0,0]=c[0,63]=0; q=g[y*16:y*16+40,x*16:x*16+64]; q[c>0]=c[c>0]
        if k=='slab':
            c=np.full((24,48),11); c[0]=c[15]=1; c[:16,0]=c[:16,47]=1; c[1:3,1:47]=15; c[3,1:47]=12; c[13:15,1:47]=10; c[5:12,6:42]=10; c[6:12,7:42]=11; c[11,7:42]=12
            for i in(12,22,32): c[7:10,i:i+4]=14; c[7,i:i+2]=15
            c[16:]=0; c[16:19,4:44]=10; c[19,6:42]=1; q=g[y*16:y*16+24,x*16:x*16+48]; q[c>0]=c[c>0]
        if k=='post':
            c=np.zeros((32,16),int); v=np.array([1,10,11,12,15,12,12,11,11,11,10,10,10,10,1,0]); c[:]=v; c[:,15]=1; c[0:8]=np.array([1,11,12,15,15,12,12,12,11,11,11,11,10,10,10,1]); c[0]=c[8]=1; c[7,1:15]=10; c[18:20,1:15]=10; c[20,1:14]=12
            for i,d in enumerate((3,4,6,5,3,2,4,6,7,5,3,2,3,5,4,3)): c[0:d,i]=8; c[d,i]=6; c[0,i]=9
            g[y*16-32:y*16,x*16:x*16+16]=c
    yy,xx=np.mgrid[0:16,0:16]; sp=np.where(abs((xx%8)-3.5)*2<yy-.5,np.where(xx%8<3,15,np.where(xx%8<4,12,np.where(xx%8<6,11,10))),0); sp[(abs((xx%8)-3.5)*2>=yy-2.5)&(sp>0)&(xx%8>4)]=1
    for x,y in np.argwhere(L==6): q=g[y*16:y*16+16,x*16:x*16+16]; q[sp>0]=sp[sp>0]
    return g
def blocks():       # 32 x 32 plate for the scroll tests, 0 1 / 2 3
    c=np.zeros((32,32),int); yy,xx=np.mgrid[0:32,0:32]; X=(xx-15.5)/16; Y=(yy-15.5)/16; c[:]=ramp(np.clip(.62-.3*Y-.18*X,0,.99),[10,11,11,12],dith=.4); c[:2]=15; c[:,:2]=12; c[30:]=10; c[:,30:]=10; c[0]=c[31]=1; c[:,0]=c[:,31]=1; r=np.hypot(X,Y); o=(r<.72); c[o]=ramp(np.clip(.5+.5*Y+.3*X,0,.99),[10,11],dith=.3)[o]
    s=np.zeros((32,32),bool); im=Image.new('L',(32,32),0); ImageDraw.Draw(im).polygon([(18,5),(8,18),(15,18),(12,27),(24,13),(17,13),(21,5)],fill=1); s=np.array(im)>0; sh=np.roll(s,(1,1),(0,1)); c[sh]=1; c[s]=14; c[s&(yy<12)]=15; c[s&(yy>20)]=4
    for a,b in((4,4),(27,4),(4,27),(27,27)): c[a-1:a+2,b-1:b+2]=10; c[a-1,b-1:b+1]=15
    return c
# ---- road, seen from behind the runner: 96 lines, far to near, in two versions with the stripes swapped
ROAD=[(96,160,255),(0,96,32),(32,160,32),(64,192,64),(64,64,96),(96,96,128),(224,32,64),(255,255,255),(255,224,64),(128,224,96),(32,32,64),(160,96,64),(0,0,0),(0,0,0),(0,0,0),(255,255,255)]
def road(v):
    g=np.zeros((96,512),int); rng=np.random.default_rng(2)
    for s in range(96):
        hw=5+s*1.42; z=900/(s+7); band=(int(z*.12+v*1.0)&1); x=abs(np.arange(512)-255.5); q=x/hw; r=np.full(512,2 if band else 3)
        r[q<1.22]=6 if band else 7; r[q<1.04]=4 if band else 5; r[(q<1.0)&(q>.95)]=7; r[(q<.03+.4/hw)&(band==1)]=8; r[(q>.31)&(q<.345)&(band==1)&(s>12)]=7; g[s]=r
    return g
# ---- hall: floor of 64 lines (its ceiling is the same, read backwards), 64 lines of wall
HALL=[(0,0,0),(32,0,32),(64,0,64),(64,32,128),(96,64,192),(160,128,255),(128,0,64),(192,32,96),(255,96,128),(32,32,96),(64,96,192),(255,192,64),(255,255,192),(96,32,32),(160,96,64),(255,255,255)]
PERIOD=[int(round(170*(s+16)/80)) for s in range(64)]
def hall_floor():
    g=np.zeros((64,512),int); x=np.arange(512)-255.5
    for s in range(64):
        k=(s+16)/80; u=x/PERIOD[s]*2+.5; v=1.7/k; fu=u-np.floor(u); fv=v-np.floor(v); c=(np.floor(u)+np.floor(v)).astype(int)%2; far=k<.38
        r=np.where(c==1,(4 if k>.62 else 3),(7 if k>.5 else 6)); d=abs(fu-.5)+abs(fv-.5); r=np.where((d<.3)&(d>.2)&~np.bool_(far),np.where(c==1,5,8),r); r=np.where((d<.1)&~np.bool_(far),11,r); e=np.minimum(np.minimum(fu,1-fu)*PERIOD[s]/2,99)<max(.6,k*1.2); r=np.where(e,np.where(c==1,2,2),r); dv=.045/k*.6
        if fv<dv: r=np.where(c==1,5,8)
        if fv>1-dv: r[:]=2
        g[s]=r
    return g
def hall_wall():
    g=np.zeros((64,128),int); yy,xx=np.mgrid[0:64,0:128]; x=xx%64; bx=(xx+(yy//8%2)*8)%16; g[:]=np.where((yy%8==7)|(bx==15),2,np.where((yy%8==0)|(bx==0),4,3)); a=abs(x-31.5); arch=((a<17)&(yy>24))|(np.hypot(a,yy-24)<17); rim=(((a<21)&(yy>24))|(np.hypot(a,yy-24)<21))&~arch
    g[rim]=np.where(((np.arctan2(yy-24,a)*6).astype(int)%2==0),5,4)[rim]; sky=ramp(np.clip((yy-6)/50,0,.99),[2,9,9,10,10],dith=.7); g[arch]=sky[arch]; rng=np.random.default_rng(8)
    for _ in range(26): a0,b0=rng.integers(8,40),rng.integers(0,128); g[a0,b0]=15 if arch[a0,b0] else g[a0,b0]
    moon=np.hypot(xx-24-0,yy-22)<7; g[moon&arch]=12; g[arch&(x>30)&(x<33)]=1; g[arch&(yy%20==14)]=1; g[58:]=np.where(yy[58:]%6<2,5,4); g[62:]=2; g[:3]=np.where(yy[:3]<1,2,5); g[3:5]=3
    t=abs((xx+32)%64-32); fl=(t<3)&(yy>24)&(yy<34); g[(t<2)&(yy>=34)&(yy<44)]=14; g[(t<4)&(yy>=33)&(yy<36)]=11; g[fl&(t<=(yy-23)/3)]=11; g[(t<1.5)&(yy>28)&(yy<34)]=12; return g
def pillar():        # 48 x 224, for the nearest layer
    yy,xx=np.mgrid[0:224,0:48]; w=np.where((yy<20)|(yy>=204),23.5,np.where((yy<28)|(yy>=196),20,16)); q=(xx-23.5)/w; fl=np.where((yy>=28)&(yy<196),.12*np.sin(xx*1.6),0); v=np.clip(.55-.62*q-.5*np.maximum(0,-q-.7)+fl,0,.99); g=ramp(v,[1,2,3,3,4,5],dith=.3); g[abs(q)>1]=0; b=(yy==19)|(yy==27)|(yy==204)|(yy==196)|(yy==2)|(yy==221); g[b&(abs(q)<=1)]=1; r=((yy>=20)&(yy<27))|((yy>196)&(yy<204)); g[r&(abs(q)<=1)]=ramp(v,[13,14,11,11,12],dith=.3)[r&(abs(q)<=1)]; o=abs(q)>1-1.2/w; g[o&(abs(q)<=1)]=1; return g
# ---- city at night, 256 wide, 96 high
CITY=[(0,0,0),(32,0,32),(0,0,64),(32,32,96),(64,64,128),(96,96,192),(32,0,64),(64,32,96),(128,64,128),(255,192,64),(255,255,160),(224,64,64),(192,224,255),(0,96,160),(96,224,255),(255,255,255)]
def city():
    g=np.zeros((96,256),int); rng=np.random.default_rng(12)
    def tower(x,w,h,face,side,lit,step,roof=0):
        t=96-h
        for xx in range(x,x+w):
            c=side if xx-x>=w*.7 else face; q=xx%256; g[t:,q]=c
            if xx==x or xx==x+w-1: g[t:,q]=1
        for xx in range(x,x+w): g[t,xx%256]=5 if face>2 else 3
        for y in range((t+8)//8*8,96,8):
            for xx in range((x+4)//4*4,x+w-3,step):
                if rng.random()<lit: c=[9,9,10,14][rng.integers(0,4)]; g[y+1:y+4,xx%256]=c; g[y+1:y+4,(xx+1)%256]=c
                else: g[y+1:y+4,xx%256]=2; g[y+1:y+4,(xx+1)%256]=2
        if roof==1: g[t-14:t,(x+w//2)%256]=1; g[t-14:t-12,(x+w//2)%256]=11
        if roof==2:
            for i in range(8): g[t-i-1,[q%256 for q in range(x+3+i,x+w-3-i)]]=face if i<7 else 1
        if roof==3: g[t-9:t-2,[q%256 for q in range(x+5,x+15)]]=8; g[t-9,[q%256 for q in range(x+5,x+15)]]=1; g[t-2:t,[(x+6)%256,(x+13)%256]]=1
    for x,w,h,r in((0,32,62,1),(40,24,76,2),(72,40,54,0),(120,24,80,1),(150,32,58,2),(190,28,72,0),(224,30,64,3)): tower(x,w,h,6,2,.25,4,r)
    for x,w,h,r in((-8,40,34,3),(30,32,50,0),(64,28,40,1),(94,44,30,3),(136,32,54,2),(170,36,36,0),(204,44,44,3)): tower(x,w,h,3,7,.45,4,r)
    g[92:]=1; return g
FIREC=[(0,0,0),(32,0,32),(96,0,0),(160,0,0),(224,32,0),(255,96,0),(255,160,0),(255,224,32),(255,255,160),(255,255,255),(0,0,0),(0,0,0),(224,224,255),(255,64,64),(255,192,32),(255,255,255)]
def fire(n=6):       # 128 x 64, n steps that close into a loop
    rng=np.random.default_rng(6); F=[]; yy,xx=np.mgrid[0:64,0:128]; P=[(rng.random()*128,rng.random(),rng.uniform(.55,1.15),rng.random()*6.3) for _ in range(46)]
    for k in range(n):
        f=np.clip((yy-50)/14,0,1)*.9
        for x,ph,sz,w in P:
            life=(k/n+ph)%1; cy=64-life*58*sz; cx=x+4*np.sin(life*5+w); rx=(9.5*(1-life)**.8+1.2)*sz; ry=rx*1.55; dx=(xx-cx+64)%128-64; f=f+1.05*(1-life*.55)*np.exp(-((dx/rx)**2+((yy-cy)/ry)**2)*1.5)
        F.append(np.where(f<.3,0,ramp(np.clip((f-.3)/1.75,0,.99),[2,3,4,5,6,7,8],dith=.3)))
    return F
# ---- chase: stripes of 15 colour numbers that run to a point; the floor itself is only in the colours, one set for each line
def stripes():      # 96 lines, 320 wide
    x=np.arange(320)-159.5; g=np.zeros((96,320),int)
    for s in range(96): k=(s+10)/105; g[s]=1+(np.floor(x/k/8.2+7.5*8).astype(int)%15)
    return g
def floor_colours():        # 64 rows of 15
    rng=np.random.default_rng(4); c=np.zeros((64,15,3))
    for v in range(64):
        for u in range(15):
            k=(v//32)%2; uu=(u+(8 if k else 0))%15; q=v%32; base=np.array((214,150,84) if uu<7 else (150,92,60),float)
            base=base*(1+.035*np.sin(v*1.7+u*2.3)+.02*rng.standard_normal()); e=q<3 or uu in(0,7); d=q>28 or uu in(6,14); base=base*1.3 if e and not d else base*.62 if d else base
            if uu in(2,3,4) and 9<q<23 and not(uu==3 and 13<q<19): base=np.array((232,196,92))*(1 if q>12 else 1.12)
            if uu in(10,11) and 11<q<21: base=np.array((96,150,64))*(1.1 if q<15 else .85)
            c[v,u]=base
    return np.clip(c,0,255)
# ---- seen from above: ground for a map whose places turn while its tiles do not
GROUND=[(32,96,32),(32,128,32),(64,128,32),(32,96,64),(64,160,32),(64,128,64),(32,64,32),(0,0,0),(224,192,128),(192,160,96),(0,64,160),(0,96,192),(32,128,224),(96,192,255),(224,255,255),(160,192,96)]
def ground():       # 8 kinds of 4 tiles
    rng=np.random.default_rng(9); o=[]
    for a,b,n in((1,2,.3),(1,2,.6),(2,4,.25),(2,4,.5),(1,5,.4),(3,1,.4),(3,6,.3),(5,2,.35)):
        for _ in range(4): t=np.where(rng.random((8,8))<n*.5,b,a); t=np.where(rng.random((8,8))<.06,4,t); o.append(t)
    return o
def ground_map():   # 64 x 64 kinds, repeats
    rng=np.random.default_rng(17); n=fractal(rng,64,64,4,4,3); n=(np.argsort(np.argsort(n.ravel())).reshape(64,64)/4096*8).astype(int); return n*4+rng.integers(0,4,(64,64))
def shore():        # 1 deep water, then 9 directions (0..90 degrees) x 8 distances of the water's edge
    o=[]; yy,xx=np.mgrid[0:8,0:8]-3.5; w=np.full((8,8),11); w[2,1:5]=12; w[6,4:8]=12; w[5,0:2]=10; o.append(w)
    for d in range(9):
        a=np.pi/2*d/8
        for k in range(8): s=xx*np.cos(a)+yy*np.sin(a)+(k-3.5)*1.55; t=np.where(s<-3.4,w,np.where(s<-2.2,13,np.where(s<-1.,14,np.where(s<1.6,8,np.where(s<2.8,9,0))))); o.append(t)
    return o
def crown(r,seed):  # a tree from above
    g=np.zeros((2*r,2*r),int); rng=np.random.default_rng(seed); b=[(r+np.cos(a)*r*.52,r+np.sin(a)*r*.52,r*.4) for a in np.arange(7)*.9]+[(r+np.cos(a)*r*.25,r+np.sin(a)*r*.25,r*.42) for a in np.arange(4)*1.6]; clump(g,rng,b,[6,7,7,8,8,9],wrap=False,bumps=.25,dith=.3); o=g>0; e=np.zeros_like(o); p=np.pad(o,1)
    for ax,s in((0,1),(0,-1),(1,1),(1,-1)): e|=np.roll(p,s,ax)[1:-1,1:-1]
    g[o&~(np.roll(p,1,0)&np.roll(p,-1,0)&np.roll(p,1,1)&np.roll(p,-1,1))[1:-1,1:-1]]=1; return g
if __name__=='__main__':
    import sys; L,k=level(); P=lambda g,p: np.array(p,'u1')[g]; pg=level_picture(L,k); print(len({pg[y:y+8,x:x+8].tobytes() for y in range(0,224,8) for x in range(0,4096,8)}))
    bg=lambda g,p: np.where((g==0)[...,None],np.uint8([110,150,230]),P(g,p)).astype('u1')
    f=np.concatenate([np.concatenate(font()[16*i:16*i+16],1) for i in range(6)]); pad=lambda a,h,w: np.pad(a,((0,h-a.shape[0]),(0,w-a.shape[1])))
    A=np.concatenate([bg(pg[:,:1024],WORLD),bg(pg[:,1024:2048],WORLD)])
    B=np.concatenate([bg(pad(np.concatenate([pad(f,48,136),pad(logo(),48,296),pad(blocks(),48,40)],1),48,1024),WORLD),np.concatenate([bg(road(0),ROAD),bg(road(1),ROAD)],1),np.concatenate([bg(hall_floor(),HALL),bg(np.tile(hall_wall(),(1,4)),HALL)],1),np.concatenate([bg(np.tile(city(),(1,2)),CITY),bg(pad(np.concatenate(fire()[:4],1),96,512),FIREC)],1),bg(np.tile(pad(pillar(),224,128),(1,8)),HALL)])
    Image.fromarray(A).resize((2048,896),0).save(sys.argv[1]+'a.png'); Image.fromarray(B).resize((2048,B.shape[0]*2),0).save(sys.argv[1]+'b.png')
