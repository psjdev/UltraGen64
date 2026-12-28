# Pictures, palettes, level and tables of the test game, all drawn here.
import numpy as np
from PIL import Image, ImageDraw, ImageFont
O='build/'
def w(n,b): open(O+n+'.bin','wb').write(bytes(b))
def tiles(im):      # HxW of 0..15 -> list of 32 byte tiles, row by row
    h,wd=im.shape
    return [bytes((im[y+r,x+c]<<4|im[y+r,x+c+1]) for r in range(8) for c in range(0,8,2)) for y in range(0,h,8) for x in range(0,wd,8)]
def sprite(im):     # column by column, as sprites want it
    h,wd=im.shape; t=tiles(im); W=wd//8; H=h//8
    return b''.join(t[y*W+x] for x in range(W) for y in range(H))
def rgb(r,g,b): return (b>>5<<9)|(g>>5<<5)|(r>>5<<1)
bayer=np.array([[0,8,2,10],[12,4,14,6],[3,11,1,9],[15,7,13,5]])/16
rng=np.random.default_rng(7)
# font
f=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf',8); out=b''
for c in range(32,128):
    im=Image.new('L',(8,8),0); ImageDraw.Draw(im).text((1,-1),chr(c),font=f,fill=255); a=(np.array(im)>110)
    s=np.zeros_like(a); s[1:,1:]=a[:-1,:-1]; g=np.where(a,15,np.where(s,1,0)).astype(int); out+=b''.join(tiles(g))
w('font',out)
# far picture, 256 x 224, repeated: hills, trees; colour 0 is the sky (backdrop)
H,W=224,256; g=np.zeros((H,W),int); x=np.arange(W); t=2*np.pi*x/W
def hill(base,amps): return base+sum(a*np.sin(k*t+p) for k,a,p in amps)
Y=np.arange(H)[:,None]; D=np.tile(bayer,(H//4,W//4))
def shade(mask,cols,v): 
    i=np.clip(np.floor(v*(len(cols)-1)+D),0,len(cols)-1).astype(int); g[mask]=np.array(cols)[i][mask]
for cx,cy,r in((40,60,13),(58,54,17),(78,61,12),(170,84,10),(186,78,15),(204,85,11)):
    X=np.arange(W)[None]; m=((X-cx)**2+((Y-cy)*1.6)**2<r*r)&(Y<cy+5); shade(m,[2,1,1],np.clip((cy+6-Y)/14,0,1)*np.ones((1,W)))
m1=hill(118,((1,14,0.4),(3,9,1),(7,4,2),(13,2,0))); shade(Y>=m1[None],[3,4,5],np.clip((Y-m1)/60,0,1))
m2=hill(150,((2,9,2),(5,6,0.5),(11,2,1))); shade(Y>=m2[None],[6,7,8],np.clip((Y-m2)/40,0,1))
m3=hill(178,((1,4,3),(16,5,0),(32,3,1))); shade(Y>=m3[None],[9,10,11],np.clip((Y-m3)/30,0,1))
sh=Y>=200; shade(np.broadcast_to(sh,g.shape),[12,13,14],((Y*3+8*np.sin(4*t)[None]*np.ones((H,1)))%16)/16)
uniq={}; bm=[]; tl=[]
def flips(a): return ((a,0),(a[:,::-1],0x800),(a[::-1],0x1000),(a[::-1,::-1],0x1800))
for y in range(28):
    for xx in range(32):
        a=g[y*8:y*8+8,xx*8:xx*8+8]
        for b,fl in flips(a):
            k=b.tobytes()
            if k in uniq: bm.append(uniq[k]|fl); break
        else: uniq[a.tobytes()]=len(tl); bm.append(len(tl)); tl.append(tiles(a)[0])
print('far tiles',len(tl)); assert len(tl)<=512
w('bg',b''.join(tl)); w('bgmap',np.array(bm,'>u2').tobytes())
# near blocks, 16 x 16 each: 0 empty 1 grass 2 earth 3 brick 4 stone top 5 pillar 6 spikes 7 see-through grid
bl=np.zeros((8,16,16),int); yy,xx=np.mgrid[0:16,0:16]
n=rng.random((16,16)); earth=np.where(n<.12,5,np.where(n<.75,3,4)); bl[2]=earth
bl[1]=earth; edge=4+np.array([1,2,1,0,1,3,2,1,0,1,2,3,1,0,2,1]); bl[1][yy<edge[None]]=7; bl[1][yy<edge[None]-2]=8; bl[1][yy<1]=9
br=np.where((yy%8==7)|((xx+(yy//8)*4*2)%16==15)|((xx+(yy//8)*8)%8==7)&(yy%8==7),2,11); br=np.where((yy%8==0)&(br==11),12,br); bl[3]=br
bl[4]=np.where(yy<2,14,np.where(yy>13,2,13)); bl[5]=np.array([0,0,2,13,14,14,13,13,13,12,12,2,2,2,0,0])[None]
bl[6]=np.where(abs((xx%8)-3.5)*2<yy-1,np.where(xx%8<4,14,13),0); bl[7]=np.where((xx%8==0)|(yy%8==0),6,0)
w('fg',b''.join(b''.join(tiles(b)) for b in bl))
# sprites: 0 ball 32x32, 16 disc of light 32x32, 32 disc of shadow, 48 runner 4 x 24x32 (12 tiles each), 96 beetle 2 x 16x16, 104 coin 4 x 16x16, 120 spark 8x8, 121 point 8x8
S=b''; yy,xx=np.mgrid[0:32,0:32]; X=(xx-15.5)/15.5; Yy=(yy-15.5)/15.5; r2=X*X+Yy*Yy; z=np.sqrt(np.clip(1-r2,0,1)); l=np.clip(-.45*X-.55*Yy+.7*z,0,1); d=np.tile(bayer,(8,8))
b=np.where(r2<1,1+np.clip(np.floor(l*6+d),0,6),0).astype(int); b[(((np.arctan2(X,z+1e-9)*4/np.pi+4).astype(int)+(np.arcsin(np.clip(Yy,-1,1))*4/np.pi+4).astype(int))%2==0)&(r2<1)]+=0
S+=sprite(b); S+=sprite(np.where(r2<1,14,0)); S+=sprite(np.where(r2<1,15,0))
def runner(k):
    im=Image.new('P',(24,32),0); d=ImageDraw.Draw(im); sw=[7,2,-7,-2][k]; bob=[0,1,0,1][k]
    d.line((12,20+bob,12-sw,30),fill=9,width=4); d.line((12,20+bob,12+sw,30),fill=10,width=4)
    d.line((12-sw,30,15-sw,30),fill=13,width=2); d.line((12+sw,30,15+sw,30),fill=13,width=2)
    d.ellipse((6,10+bob,17,22+bob),fill=11); d.ellipse((8,11+bob,15,18+bob),fill=12); d.line((11,14+bob,11+sw,19+bob),fill=8,width=3)
    d.ellipse((5,0+bob,19,12+bob),fill=8); d.pieslice((4,-1+bob,19,10+bob),180,360,fill=11); d.rectangle((12,5+bob,21,6+bob),fill=11); d.rectangle((15,7+bob,16,9+bob),fill=1)
    return np.array(im)
for k in range(4): S+=sprite(runner(k))
def beetle(k):
    im=Image.new('P',(16,16),0); d=ImageDraw.Draw(im)
    for i in(3,7,11): d.line((i,11,i+(1 if k else -1),15),fill=1,width=1)
    d.pieslice((0,3,15,20),180,360,fill=11); d.arc((1,4,14,19),200,300,fill=12); d.line((8,3,8,11),fill=1); d.rectangle((1,9,2,10),fill=7); return np.array(im)
for k in(0,1): S+=sprite(beetle(k))
for k in range(4):
    im=Image.new('P',(16,16),0); d=ImageDraw.Draw(im); q=[7,5,1,5][k]; d.ellipse((8-q,1,7+q,14),fill=13); q > 1 and d.ellipse((9-q,2,6+q,13),outline=14); S+=sprite(np.array(im))
s=np.zeros((8,8),int); s[3:5,:]=14; s[:,3:5]=14; s[2:6,2:6]=7; S+=sprite(s); s=np.zeros((8,8),int); s[2:6,2:6]=6; s[1:7,3:5]=6; s[3,3]=7; s[3:5,1:7]=6; s[2:4,3]=7; S+=sprite(s)
w('spr',S)
# picture copied anew every frame: 8 steps of a turning pattern, 128 x 112
fr=b''
for k in range(8):
    a=k*np.pi/16; yy,xx=np.mgrid[0:112,0:128]; X=xx-63.5; Yy=yy-55.5; zoom=1+.0*k
    u=(X*np.cos(a)-Yy*np.sin(a))*zoom; v=(X*np.sin(a)+Yy*np.cos(a))*zoom; r=np.hypot(X,Yy)
    c=((np.floor(u/16)+np.floor(v/16))%2).astype(int); lum=np.clip(1.15-r/75,0,1); q=np.clip(np.floor(lum*6+np.tile(bayer,(28,32))),0,6).astype(int)
    p=np.where(c==1,1+q,8+q); p[r>55]=0; fr+=b''.join(tiles(p))
w('cube',fr)
P=[[(0,0,0),(32,32,32),(64,32,32),(128,64,32),(160,96,32),(96,32,0),(64,96,128),(32,128,32),(64,192,64),(160,255,96),(255,255,0),(192,64,32),(224,128,64),(128,128,160),(192,192,224),(255,255,255)],
   [(96,160,255),(255,255,255),(192,224,255),(128,128,224),(96,96,192),(64,96,160),(64,160,160),(32,128,128),(32,96,96),(64,192,64),(32,160,32),(0,96,32),(0,96,224),(32,128,255),(96,192,255),(255,0,0)],
   [(0,0,0),(32,0,32),(64,0,64),(96,32,128),(128,64,192),(160,96,255),(192,160,255),(255,255,255),(255,192,128),(32,32,160),(64,64,224),(192,32,32),(255,96,64),(224,160,0),(255,224,64),(96,96,96)],
   [(0,0,0),(32,0,0),(64,0,0),(128,32,0),(192,64,0),(224,128,0),(255,192,32),(255,255,128),(0,0,32),(0,0,96),(0,32,160),(0,96,192),(32,160,224),(96,224,255),(192,255,255),(255,255,255)]]
w('pals',np.array([rgb(*c) for p in P for c in p],'>u2').tobytes())
# level: 256 columns of 14 blocks, column by column
L=np.zeros((256,14),int); h=12; gap=0
for x in range(256):
    if gap: gap-=1
    elif x>12 and x%17==0: gap=2
    elif x%9==0: h=int(np.clip(h+rng.integers(-1,2),10,12))
    if not gap or x<12: L[x,h]=1; L[x,h+1:]=2
    if x%23 in(5,6,7,8): L[x,7]=3
    if x%31 in(14,15,16): L[x,5]=4
    if x%31==20 and not gap: L[x,h-3:h]=5; 
    if x%41==30 and not gap: L[x,h-1]=6
    if x%23==6: L[x,3]=7
L[:12,:]=0; L[:12,12]=1; L[:12,13]=2; w('level',L.astype('u1').tobytes())
w('sine',np.round(127*np.sin(np.arange(256)*np.pi/128)).astype('i1').tobytes())
