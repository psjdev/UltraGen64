# Everything the test game shows, as the chip wants it: tiles, maps, palettes, tables. Drawn from the models and painters
# next to this file; build/art.h tells main.c how much there is of it.
import numpy as np, os
from multiprocessing import Pool
import hero, cast, far, places, portrait
from model import render
O='build/'; H=['// made by art.py']
def w(n,b): open(O+n+'.bin','wb').write(bytes(b))
def be(a): return np.asarray(a,'>u2').tobytes()
def tiles(im):      # HxW of 0..15 -> list of 32 byte tiles, row by row
    h,wd=im.shape; a=im.astype('u1'); a=a[:,::2]<<4|a[:,1::2]; return [a[y:y+8,x:x+4].tobytes() for y in range(0,h,8) for x in range(0,wd//2,4)]
def sprite(im):     # column by column, as sprites want it
    h,wd=im.shape; t=tiles(im); W=wd//8; return b''.join(t[y*W+x] for x in range(W) for y in range(h//8))
def cut(im,parts): return b''.join(sprite(im[y:y+h,x:x+wd]) for x,y,wd,h in parts)
class Bank:         # tiles that may be used more than once, turned over too
    def __init__(s,start=()): s.n={}; s.t=[]; [s.map(a) for a in start]
    def map(s,im):
        h,wd=im.shape; m=np.zeros((h//8,wd//8),int)
        for y in range(h//8):
            for x in range(wd//8):
                a=im[y*8:y*8+8,x*8:x*8+8]
                for b,fl in((a,0),(a[:,::-1],0x800),(a[::-1],0x1000),(a[::-1,::-1],0x1800)):
                    k=tiles(b)[0]
                    if k in s.n: m[y,x]=s.n[k]|fl; break
                else: s.n[tiles(a)[0]]=len(s.t); m[y,x]=len(s.t); s.t.append(tiles(a)[0])
        return m
    def save(s,name,most): print(f'{name}: {len(s.t)} tiles of {most}'); assert len(s.t)<=most; w(name,b''.join(s.t)); H.append(f'#define N_{name.upper()} {len(s.t)}')
EMPTY=np.zeros((8,8),int)
def rgb(r,g,b): return (b>>5<<9)|(g>>5<<5)|(r>>5<<1)
def mix(p,c,k,keep=()): return [q if i in keep else tuple(min(255,int(a*(1-k)+b*k+16)//32*32) for a,b in zip(q,c)) for i,q in enumerate(p)]
def picture(a): return render(a[0](*a[1]),*a[2],**a[3])
def main():
    os.makedirs('build',exist_ok=True); C=cast; G=C.GOLD; HM=hero.MATS; jobs=[]
    def job(f,args,*a,**k): jobs.append((f,args,a,k)); return len(jobs)-1
    F=hero.frames(); jh=[job(pose,(i,),48,48,HM,ox=-2,oy=-3) for i in range(len(F))]
    jbig=[job(stride,(i,),128,112,HM,scale=2.55,ox=-2,oy=-1.6,ss=3) for i in range(16)]
    jboss=[job(C.boss,(i/8,),128,64,C.M) for i in range(8)]; jship=job(C.ship,(),256,96,C.SHIP,ox=2,ss=3)
    jbug=[job(C.bug,(k/4,),24,24,C.M,oy=-1) for k in range(4)]; jmini=[job(C.bug,(k/2,),16,16,C.M,oy=-1,scale=.66) for k in range(2)]; jdr=[job(C.drone,(k/4,),24,32,C.M,oy=-1.5) for k in range(4)]
    jcoin=[job(C.coin,(k,),16,16,G,oy=-.5) for k in range(4)]; jball=job(C.ball,(15.5,('gold','rim')),32,32,G); jsc=[job(C.coin,(0,),z,z,G,oy=-.5,scale=z/16.) for z in(8,16,24,32)]
    SZ=((8,8),(12,16),(16,16),(20,24),(24,24),(28,32),(32,32)); jsp=[[job(C.ball,(d/2-.6,(m,m)),c,c,M,oy=-(c-d)/2-.5) for d,c in SZ] for m,M in(('gold',G),('steel',C.M))]
    jrock=[job(C.boulder,(k/8,),64,64,C.STONE,oy=-.5) for k in range(8)]; jhut=[job(C.house,(k*11.25,),32,32,C.HOUSE,oy=-16,light=C.UP) for k in range(8)]; jplane=[job(C.plane,(k/2,),48,48,HM,oy=-24,light=C.UP) for k in range(2)]
    with Pool() as P: R=P.map(picture,jobs,chunksize=1)
    # ---- letters, plates and pieces for the plain tests
    w('font',b''.join(tiles(np.concatenate(places.font(),1))))
    L,kind=places.level(); pic=places.level_picture(L,kind); yy,xx=np.mgrid[0:32,0:32]
    strip=pic[184:224,16*20:16*24]; strip=next(pic[184:224,x*16:x*16+64] for x in range(20,240,4) if all(L[x+i,12]==1 and L[x+i,11]==0 for i in range(4))) 
    wall=np.where((xx+yy)%32<16,np.where((xx+yy)%16<2,3,2),np.where((xx+yy)%16<2,5,4))
    r=(np.arange(16)-7.5)/8; body=np.tile(places.ramp(np.clip(.6-.5*r-.4*(r<-.7),0,.99)[None],[1,10,11,12,12,15],dith=0),(8,1)); body[:,0]=body[:,15]=1; body[3,1:15]=10; cap=np.tile(body[:1],(16,1)); cap[0]=cap[15]=1; cap[1:3,1:15]=15; cap[5:11,4:12]=14; cap[5,4:12]=15; cap[10,4:12]=4; cap[12:15,1:15]=10
    w('fg',b''.join(tiles(places.blocks())+tiles(strip)+tiles(wall)+tiles(cap)+tiles(body)+tiles(cap[::-1])))       # 0, 16, 56, 72, 76, 78
    # ---- the landscape
    b=Bank([EMPTY]); g=far.far(); m=b.map(g); w('bgmap',be(m)); b.save('bg',512); H.append(f'#define N_BGTOP {int((m[:21]&0x7ff).max())+1}')
    # ---- sprites that are always there: 0 ball, 16 disc of light, 32 of shadow, 48 drones, 96 small bugs, 104 coins, 120 spark, 121 light, 122 bugs, 158 stars, 161 shadow on the ground
    q=np.hypot(xx-15.5,yy-15.5)<15.5; S=sprite(R[jball])+sprite(np.where(q,14,0))+sprite(np.where(q,15,0)); S+=b''.join(sprite(R[i]) for i in jdr+jmini+jcoin)
    dots=lambda *r: np.array([[{'.':0,'+':7,'o':15,'#':10,'*':6}[c] for c in l] for l in r])
    st=[dots('...##...','...##...','..#oo#..','##oooo##','##oooo##','..#oo#..','...##...','...##...'),dots('........','...#....','...o....','.#o#o#..','...o....','...#....','........','........'),dots('........','........','...+....','..+#+...','...+....','........','........','........')]
    lamp=dots('..****..','.*++++*.','*++oo++*','*+o##o+*','*+o##o+*','*++oo++*','.*++++*.','..****..'); S+=sprite(st[0])+sprite(lamp)+b''.join(sprite(R[i]) for i in jbug)+b''.join(map(sprite,st))
    x8,y8=np.meshgrid(np.arange(32),np.arange(8)); S+=sprite(np.where((((x8-15.5)/15)**2+((y8-3.5)/3.6)**2<1)&((x8+y8)%2==0),1,0)); w('spr',S); assert len(S)==165*32
    # things beside the road, small to large: coins 8 16 24 32, trees 16 24 32 dots high and 32 x 64
    tree=pic[:, :]; tx=next(x for x in range(3,240) if tree_at(L,pic,x)); a=pic[80:192,tx*16-48+16:tx*16+48+16]; big=np.zeros((112,112),int); big[:,8:104]=a; t=[shrink(big,16,16),shrink(big,32,32),shrink(big,48,48),shrink(big,64,64)]
    w('roadspr',b''.join(sprite(R[i]) for i in jsc)+sprite(t[0])+sprite(t[1])+cut(t[2],((0,0,32,32),(32,0,16,32),(0,32,32,16),(32,32,16,16)))+cut(t[3],((0,0,32,32),(32,0,32,32),(0,32,32,32),(32,32,32,32))))
    w('spheres',b''.join(sprite(R[i]) for k in jsp for i in k))
    # ---- the hero, in four sprites of 32x32 16x32 32x16 16x16, and large
    w('hero',b''.join(cut(R[i],((0,0,32,32),(32,0,16,32),(0,32,32,16),(32,32,16,16))) for i in jh+jplane)); w('large',b''.join(b''.join(tiles(R[i])) for i in jbig))
    w('boss',b''.join(cut(R[i],[(x,y,32,32) for y in(0,32) for x in(0,32,64,96)]) for i in jboss)); w('fire',b''.join(b''.join(tiles(f)) for f in places.fire()))
    b=Bank([EMPTY]); w('shipmap',be(b.map(R[jship]))); b.save('ship',348)
    b=Bank([EMPTY]); w('logomap',be(b.map(places.logo()))); b.save('logo',224)
    # ---- the level: 256 x 14 places for the game, and the picture in blocks of 16 x 16
    b=Bank([EMPTY]); m=b.map(pic); n={}; look=np.zeros((256,14),int); T=[]
    m=np.where((m&0x7ff)<224,m+0x400,m-224+0x80); m[(m&0x7ff)==0x400]=0
    for x in range(256):
        for y in range(14): k=tuple(m[y*2:y*2+2,x*2:x*2+2].T.ravel()); look[x,y]=n.setdefault(k,len(n)); T.append(k) if len(T)<len(n) else 0
    print('level:',len(T),'blocks'); b.save('lv',352); w('level',L.astype('u1').tobytes()); c=[0]*256
    for x,(k,y) in kind.items(): c[x:x+(4 if k=='isle' else 3 if k=='slab' else 0)]=[y*16-20]*(4 if k=='isle' else 3 if k=='slab' else 0)
    for x in range(16,250,27): c[x:x+3]=[max(0,min(int(np.argmax(L[i]>0))*16 for i in range(x,x+3))-44)]*3 if not any(c[x-1:x+4]) and (L[x:x+3,11:].any(1)).all() else c[x:x+3]
    w('coinrow',bytes(c)); w('look',be(look*8)); w('blk',be(T))
    # ---- road, hall, city
    b=Bank([EMPTY]); w('roadmap',be(b.map(np.concatenate([places.road(0),places.road(1)])))); b.save('road',512); w('roadz',be([int(108/(s+7)*256)&0xffff for s in range(96)]))
    b=Bank([EMPTY]); w('hallmap',be(np.concatenate([b.map(places.hall_floor()),np.tile(b.map(places.hall_wall()),(1,4))]))); b.save('hall',512); b=Bank([EMPTY]); w('pillarmap',be(b.map(places.pillar()))); b.save('pillar',224); w('period',be(places.PERIOD))
    b=Bank([EMPTY]); w('citymap',be(b.map(places.city()))); b.save('city',512)
    # ---- chase: the stripes twice, once for each of the two palettes that take turns; the floor's colours, 16 words a row
    b=Bank([EMPTY]); w('chasemap',be(b.map(places.stripes()))); b.save('chase',512); w('floor',be([[rgb(*(int(v) for v in np.minimum(255,c+16))) for c in r]+[0] for r in places.floor_colours()])); w('chasez',be([int(9000/(s+10))&0xffff for s in range(96)]))
    w('rock',b''.join(cut(R[i],((0,0,32,32),(32,0,32,32),(0,32,32,32),(32,32,32,32))) for i in jrock))
    # ---- from above: ground, shore, then sprites: huts, crowns of 32 24 16 dots, shadow
    q=np.hypot(xx-15.5,yy-15.5)<14; w('above',b''.join(b''.join(tiles(t)) for t in places.ground()+places.shore())+b''.join(sprite(R[i]) for i in jhut)+sprite(places.crown(16,1))+sprite(places.crown(12,2))+sprite(places.crown(8,3))+sprite(np.where(q&((xx+yy)%2==0),1,0)))
    w('groundmap',be(places.ground_map())); w('shoredir',bytes(int(round(np.degrees(np.arctan2(y,max(x,1e-6)))/11.25)) for y in range(16) for x in range(16)))
    # ---- the picture of many colours
    P,A,ix,mode=portrait.reduce(portrait.scene()); w('picture',b''.join(tiles(ix))+b''.join(sprite(np.where(mode==1,15,np.where(mode==2,14,0))[y:y+32,x:x+32]) for y in range(0,160,32) for x in range(0,256,32))); w('pictile',be(A*0x2000)); print('picture:',len(np.unique(portrait.show(P,A,ix,mode).reshape(-1,3),axis=0)),'colours')
    # ---- palettes: 20 sets of 4
    day=far.PAL; W=places.WORLD; HP=hero.PAL; CP=cast.PAL; night=mix(day,(0,0,96),.68,()); night[0]=(0,0,64); dusk=mix(day,(224,64,96),.42); dusk[0]=(224,96,96); sea=mix(day,(0,96,160),.5); sea[0]=(32,96,192); red=mix(day,(96,0,32),.62); red[0]=(64,0,32); stormy=mix(day,(64,64,96),.4); stormy[0]=(64,64,128)
    plain=[(0,0,0),(0,0,0),(32,96,192),(64,160,224),(32,64,160),(64,128,224)]+[(0,0,0)]*10; beam=[(0,0,32),(96,128,192),(255,255,192)]+[(255,255,255)]*13; dark=lambda p,k: mix(p,(0,0,32),k)
    sets=[(W,night,HP,CP),(W,plain,HP,HP),(W,day,HP,CP),(W,sea,HP,CP),(W,stormy,HP,CP),(W,dusk,HP,CP),(W,day,HP,CP),(W,day,HP,CP),(W,red,HP,CP),(W,day,HP,places.ROAD),(W,places.HALL,HP,CP),(W,dusk,HP,cast.SHIPPAL),(places.FIREC,red,HP,CP),(places.CITY,beam,HP,CP),(W,day,HP,CP),(W,places.GROUND,HP,CP),None,(W,day,HP,CP),(W,dark(night,.4),HP,CP),(W,dusk,HP,CP)]
    raw=[tuple(int(v)*32 for v in c) for p in P for c in [(0,0,0),*p]]; sets[16]=[raw[i*16:i*16+16] for i in range(4)]
    w('pals',be([rgb(*c) for s in sets for p in s for c in p])); w('fade',be([rgb(*c) for k in range(8) for c in mix(HP,(32,0,32),.75*(1-k/7))]))
    # skies: colour of the backdrop on each of 232 lines, then for each of 29 steps of 8 lines
    themes=[[(0,64,192),(64,128,255),(128,192,255),(224,224,255)],[(64,32,128),(160,32,128),(255,96,96),(255,192,96),(255,224,160)],[(0,0,32),(0,0,96),(32,32,128),(96,64,160),(192,96,128)],[(32,0,32),(96,0,32),(160,32,0),(224,96,0)],[(64,32,128),(160,32,128),(255,96,96),(255,192,96),(255,96,96),(160,32,128),(64,32,128)]]; o=[]
    for th in themes:
        y=np.arange(232)/(223.99 if th[0]==th[-1] else 190); th=np.array(th,float); p=np.clip(y,0,.999)*(len(th)-1); i=p.astype(int); c=th[i]+(th[i+1]-th[i])*(p-i)[:,None]; v=c/36.43
        dither=np.array([.125,.625,.375,.875]*58)[:,None]; q=np.minimum(7,np.floor(v+dither)).astype(int); z=np.minimum(7,np.floor(v[::8]+.5)).astype(int); o+=[int(b)<<9|int(g)<<5|int(r)<<1 for r,g,b in np.concatenate([q,z])]
    w('skies',be(o)); w('sine',np.round(127*np.sin(np.arange(256)*np.pi/128)).astype('i1').tobytes()); w('fine',be(np.round(1016*np.sin(np.arange(1024)*np.pi/512)).astype(int)&65535)); w('arc',bytes(int(round(np.sqrt(max(0,1-(i/32)**2))*255)) for i in range(33))+b'\0')
    open(O+'art.h','w').write('\n'.join(H)+'\n')
def tree_at(L,pic,x): g=pic[80:192,x*16-32:x*16+64]; return L[x,12]==1 and (L[x-3:x+4,3:12]==0).all() and (g[100:110,46:50]>1).all() and (g[90,40:43]==0).all() and (g[90,53:56]==0).all() and (g[:14]==0).all()
def shrink(a,w,h):  # the colour that most of a dot's area has
    H,W=a.shape; o=np.zeros((h,w),int)
    for y in range(h):
        for x in range(w): c=a[y*H//h:max((y+1)*H//h,y*H//h+1),x*W//w:max((x+1)*W//w,x*W//w+1)].ravel(); n=np.bincount(c,minlength=16); n[1]=n[1]*.6; o[y,x]=n.argmax()
    return o
def pose(i): return hero.hero(**hero.frames()[i])
def stride(i): return hero.hero(**hero.run(i/16))
if __name__=='__main__': main()
