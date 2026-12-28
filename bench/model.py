# A small ray marcher that turns posed clay models into pixel art: every dot gets a colour number of a hand picked ramp.
# x to the right, y up, z towards the eye; one unit is one dot of the finished picture.
import numpy as np
LIGHT=np.array([-.5,.72,.62]); LIGHT/=np.linalg.norm(LIGHT)
def rot(axis,deg):
    c,s=np.cos(np.radians(deg)),np.sin(np.radians(deg))
    return np.array({'x':[[1,0,0],[0,c,-s],[0,s,c]],'y':[[c,0,s],[0,1,0],[-s,0,c]],'z':[[c,-s,0],[s,c,0],[0,0,1]]}[axis])
ID=np.eye(3); V=lambda *a: np.array(a,float)
class Model:
    """Parts are (distance function, material, painter, centre, reach). soft joins a part smoothly to the one before it."""
    def __init__(s): s.parts=[]
    def add(s,f,mat,c,reach,paint=None,soft=0): s.parts.append((f,mat,paint,np.asarray(c,float),reach,soft)); return s
    def ball(s,c,r,mat,R=ID,paint=None,soft=0):       # ellipsoid
        c=np.asarray(c,float); r=np.asarray(r if np.ndim(r) else (r,r,r),float)
        def f(p):
            q=(p-c)@R; a=np.sqrt(((q/r)**2).sum(-1))+1e-9; b=np.sqrt(((q/r**2)**2).sum(-1))+1e-9; return a*(a-1)/b
        return s.add(f,mat,c,r.max(),paint and (lambda p: paint((p-c)@R/r)),soft)
    def limb(s,a,b,ra,rb,mat,paint=None,soft=0):      # rounded cone from a to b
        a=np.asarray(a,float); b=np.asarray(b,float); d=b-a; n=max(d@d,1e-6)
        def f(p): t=np.clip((p-a)@d/n,0,1); return np.linalg.norm(p-a-t[...,None]*d,axis=-1)-(ra+(rb-ra)*t)
        return s.add(f,mat,(a+b)/2,np.sqrt(n)/2+max(ra,rb),paint and (lambda p: paint(np.clip((p-a)@d/n,0,1))),soft)
    def box(s,c,h,mat,R=ID,round=.5,paint=None,soft=0):
        c=np.asarray(c,float); h=np.asarray(h,float)-round
        def f(p): q=abs((p-c)@R)-h; return np.linalg.norm(np.maximum(q,0),axis=-1)+np.minimum(q.max(-1),0)-round
        return s.add(f,mat,c,np.linalg.norm(h)+round,paint and (lambda p: paint((p-c)@R)),soft)
    def ring(s,c,r,t,mat,R=ID,flat=1.,paint=None,upto=1e9):   # torus around the local z axis; upto: open where the local x is larger
        c=np.asarray(c,float)
        def f(p): q=(p-c)@R; return np.maximum(np.hypot(np.hypot(q[...,0],q[...,1])-r,q[...,2]/flat)*min(1,flat)-t,q[...,0]-upto)
        return s.add(f,mat,c,r+t*max(1,flat),paint and (lambda p: paint((p-c)@R)))
    def ear(s,c,h,w,t,mat,R=ID,b=1.9,t1=1.):      # a leaf: h high along the local y axis, w wide to each side of its foot, t thick, its sides curved (b) towards a tip t1 wide
        c=np.asarray(c,float)
        def f(p): q=(p-c)@R/(t/w,1,1); u=np.clip(q[...,1]/h,0,1); return (np.sqrt(q[...,0]**2+(q[...,1]-u*h)**2+q[...,2]**2)-(t1+(w-t1)*(1-u**b)))*t/w*.85
        return s.add(f,mat,c+R@V(0,h/2,0),h/2+w)
    def turn(s,R,at=(0,0,0)):       # the whole model
        at=np.asarray(at,float); old=s.parts; s.parts=[]
        for f,m,pt,c,r,k in old: s.parts.append((lambda p,f=f: f((p-at)@R+at),m,pt and (lambda p,pt=pt: pt((p-at)@R+at)),(c-at)@R.T+at,r,k))
        return s
    def dist(s,p,which=False):
        best=np.full(len(p),1e9); w=np.zeros(len(p),int); last=None
        for i,(f,m,pt,c,r,k) in enumerate(s.parts):
            d=np.linalg.norm(p-c,axis=-1)-r; near=d<np.minimum(best+k,4.+k)
            if near.any(): d[near]=f(p[near])
            if k: h=np.clip(.5+.5*(best-d)/k,0,1); n=d<best; best=np.where(np.abs(best-d)<k,best+(d-best)*h-k*h*(1-h),np.minimum(best,d)); w[n]=i
            else: n=d<best; best=np.where(n,d,best); w[n]=i
        return (best,w) if which else best
def render(model,w,h,mats,ox=0.,oy=0.,scale=1.,ss=4,line=1,crease=2.2,light=LIGHT):
    """Picture of w x h colour numbers. (ox, oy) is the model point at the middle of the lower edge. mats: name -> (ramp, bias, shine, weight)."""
    names=[]; H,W=h*ss,w*ss; X=((np.arange(W)+.5)/ss-w/2)/scale+ox; Y=(h-(np.arange(H)+.5)/ss)/scale+oy
    p=np.stack([np.tile(X,H),np.repeat(Y,W),np.full(W*H,200.)],-1); p[:,2]=max(c[2]+r for _,_,_,c,r,_ in model.parts)+.5; far=min(c[2]-r for _,_,_,c,r,_ in model.parts)-1
    on=np.arange(W*H); hit=np.zeros(W*H,bool)
    for _ in range(70):
        d=model.dist(p[on]); p[on,2]-=np.maximum(d,.02)*.92; done=d<.04/scale; hit[on[done]]=1; on=on[~done&(p[on,2]>far)]
        if not len(on): break
    ix=np.flatnonzero(hit); q=p[ix]; e=.12/scale; base,part=model.dist(q,True)
    n=np.stack([model.dist(q+e*a)-base for a in np.eye(3)],-1); n/=np.linalg.norm(n,axis=-1,keepdims=True)+1e-9
    occ=np.clip(sum(np.clip(model.dist(q+n*k/scale**.5)/(k/scale**.5),0,1) for k in(1.5,3.5))/2,0,1)
    lum=(.2+.8*np.clip(n@light*.62+.38,0,1))*(.55+.45*occ); half=light+V(0,0,1); half/=np.linalg.norm(half); spec=np.clip(n@half,0,1)
    mat=np.zeros(len(ix),int); keys=list(mats)
    for i,(f,m,pt,c,r,k) in enumerate(model.parts):
        s=part==i
        if s.any(): mat[s]=[keys.index(x) for x in pt(q[s])] if pt else keys.index(m)
    val=np.zeros(len(ix))
    for i,k in enumerate(keys): s=mat==i; val[s]=lum[s]+mats[k][1]+(mats[k][2]*(spec[s]**24))
    M=np.full(W*H,-1); M[ix]=mat; L=np.zeros(W*H); L[ix]=val; Z=np.full(W*H,-1e3); Z[ix]=q[:,2]
    cell=lambda a: a.reshape(h,ss,w,ss).transpose(0,2,1,3).reshape(h,w,ss*ss)
    M,L,Z=cell(M),cell(L),cell(Z); votes=np.stack([(M==i).sum(-1)*mats[k][3] for i,k in enumerate(keys)],-1); win=votes.argmax(-1); solid=(M>=0).sum(-1)>=ss*ss*.5
    same=M==win[...,None]; cnt=np.maximum(same.sum(-1),1); lum=(L*same).sum(-1)/cnt; dep=np.where(solid,(Z*(M>=0)).sum(-1)/np.maximum((M>=0).sum(-1),1),-1e3)
    out=np.zeros((h,w),int)
    for i,k in enumerate(keys):
        ramp=mats[k][0]; s=solid&(win==i); out[s]=np.array(ramp)[np.clip((lum[s]*len(ramp)).astype(int),0,len(ramp)-1)]
        if crease:          # a dark line where one part stands in front of another
            step=np.zeros((h,w),bool)
            for ax,sh in((0,1),(0,-1),(1,1),(1,-1)): z=np.roll(dep,sh,ax); step|=(z-dep>crease/scale)
            out[s&step]=ramp[0] if len(ramp)>1 else out[s&step]
    if line:
        o=np.zeros((h,w),bool)
        for ax,sh in((0,1),(0,-1),(1,1),(1,-1)):
            r=np.roll(solid,sh,ax); r[(0 if sh>0 else -1) if ax==0 else slice(None),(0 if sh>0 else -1) if ax==1 else slice(None)]=0; o|=r
        out[o&~solid]=line
    return out
