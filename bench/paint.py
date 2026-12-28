# Painted scenery: mountains, trees, clouds, water, rocks. All of it repeats sideways (px wide), and is made of colour numbers.
import numpy as np
BAYER=np.array([[0,8,2,10],[12,4,14,6],[3,11,1,9],[15,7,13,5]])/16+1/32
def ramp(v,cols,x=0,y=0,dith=.5):       # brightness 0..1 to a ramp, a little of the pattern between two steps
    h,w=v.shape; D=np.tile(BAYER,(h//4+2,w//4+2))[y%4:y%4+h,x%4:x%4+w]; return np.array(cols)[np.clip(np.floor(v*len(cols)+(D-.5)*dith),0,len(cols)-1).astype(int)]
def noise(rng,w,h,cx,cy):               # smooth noise, repeats both ways
    g=rng.random((cy,cx)); x=np.arange(w)*cx/w; y=np.arange(h)*cy/h; xi=x.astype(int); yi=y.astype(int); f=lambda t: t*t*t*(t*(t*6-15)+10); fx=f(x-xi)[None]; fy=f(y-yi)[:,None]
    a=g[yi][:,xi]; b=g[yi][:,(xi+1)%cx]; c=g[(yi+1)%cy][:,xi]; d=g[(yi+1)%cy][:,(xi+1)%cx]; return (a*(1-fx)+b*fx)*(1-fy)+(c*(1-fx)+d*fx)*fy
def fractal(rng,w,h,cx,cy,n,ridge=False,gain=.5):
    s=0; a=1; t=0
    for i in range(n):
        v=noise(rng,w,h,cx<<i,cy<<i); v=1-abs(v*2-1) if ridge else v; s=s+a*v; t+=a; a*=gain
    return s/t
def terrain(rng,w,h,peaks,tilt=.35,depth=160,rough=1.):  # a height field seen from the front and a little above; returns brightness and height, nan where there is sky
    H=np.zeros((depth,w)); x=np.arange(w)[None]; z=np.arange(depth)[:,None]
    n=fractal(rng,w,depth,8,4,5,True,.55); m=fractal(rng,w,depth,4,2,3)
    for px,pz,ph,pr in peaks:
        dx=(x-px+10*(m-.5)*(1+z*0)+w/2)%w-w/2; r=np.hypot(dx,(z-pz)*1.3)/pr+.35*(m-.5); H=np.maximum(H,ph*np.clip(1-r,0,1)**1.15)
    H=H+(n-.45)*(8+H*.42)*rough; gx=(np.roll(H,-1,1)-np.roll(H,1,1))/2; gz=np.gradient(H,axis=0)
    N=np.stack([-gx,np.ones_like(H)*1.1,-gz],-1); N/=np.linalg.norm(N,axis=-1,keepdims=True); L=np.array([-.72,.5,.48]); lum=np.clip(N@(L/np.linalg.norm(L)),0,1)
    out=np.full((h,w),np.nan); hh=np.full((h,w),np.nan)
    for d in range(depth):          # far to near
        top=(h-1-(depth-1-d)*tilt-H[d]).astype(int)
        for y in range(h): s=(y>=top)&(y<=top+6); out[y][s]=lum[d][s]; hh[y][s]=H[d][s]
    return out,hh
def clump(g,rng,blobs,cols,light=(-.5,-.75),bumps=.22,y0=None,wrap=True,dith=.35,squash=1.):
    """Many overlapping lit balls, drawn in the given order: leaves and clouds. blobs: (x, y, r)."""
    h,w=g.shape; yy,xx=np.mgrid[0:h,0:w]; l=np.array([*light,.62]); l/=np.linalg.norm(l)
    for cx,cy,r in blobs:
        dx=(xx-cx+w/2)%w-w/2 if wrap else xx-cx; dy=(yy-cy)/squash; a=np.arctan2(dy,dx); R=r*(1+bumps*np.sin(a*5+cx)*np.sin(a*3+cy)); q=(dx*dx+dy*dy)/(R*R); m=q<1
        if y0 is not None: m&=yy<y0
        z=np.sqrt(np.clip(1-q,0,1)); v=(dx*l[0]+dy*l[1])/R+z*l[2]; g[m]=ramp(np.clip(v*.62+.3,0,.999),cols,dith=dith)[m]
    return g
def cloud(w,h,seed,cols=(3,2,1,1)):
    rng=np.random.default_rng(seed); g=np.zeros((h,w),int); b=[]
    for i in range(7): t=(i+.5)/7; b.append((w*(.12+.76*t),h*.72-rng.random()*h*.12*np.sin(np.pi*t),h*(.17+.2*np.sin(np.pi*t))))
    for i in range(5): t=(i+.5)/5; b.append((w*(.25+.5*t)+rng.integers(-3,4),h*.5-h*.12*np.sin(np.pi*t),h*(.2+.12*np.sin(np.pi*t))))
    clump(g,rng,b,cols,wrap=False,bumps=.1,dith=.3); g[int(h*.86):]=0; return g
def rocks(rng,w,h,n,cols,gapcol,squash=1.3):       # packed stones, repeat both ways
    pts=[]; 
    for _ in range(4000):
        p=rng.random(2)*(w,h)
        if all(np.hypot((p[0]-a+w/2)%w-w/2,((p[1]-b+h/2)%h-h/2)*squash)>np.sqrt(w*h*squash/n)*.78 for a,b in pts): pts.append(p)
        if len(pts)>=n: break
    yy,xx=np.mgrid[0:h,0:w]; d=np.stack([np.hypot((xx-a+w/2)%w-w/2,((yy-b+h/2)%h-h/2)*squash) for a,b in pts]); o=np.argsort(d,0); d1=np.take_along_axis(d,o[:1],0)[0]; d2=np.take_along_axis(d,o[1:2],0)[0]; e=d2-d1; k=o[0]
    P=np.array(pts); dx=(xx-P[k,0]+w/2)%w-w/2; dy=(yy-P[k,1]+h/2)%h-h/2; r=np.sqrt(w*h/n)/1.7; v=.5-.33*dx/r-.45*dy/r+.12*(rng.random(len(pts))[k]-.5); g=ramp(np.clip(v,0,.999),cols,dith=.3); g[e<1.7]=gapcol; return g
