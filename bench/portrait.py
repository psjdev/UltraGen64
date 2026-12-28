# The picture with more colours than the chip has places for: Reddy at sunset, 256 x 160. One layer of tiles, each with one of
# four palettes, and a layer of sprites over it that only says "darker" or "lighter" dot by dot: every colour counts three times.
import numpy as np, hero
from model import render,Model,rot,V,LIGHT
from paint import fractal
W,H=256,160
SKIN={'buff':(238,150,84),'fur':(235,92,30),'dark':(70,38,44),'ring':(150,36,24),'cream':(255,232,205),'nose':(24,14,26),'eye':(28,14,24),'glint':(255,255,255),'lid':(120,30,20),'teal':(10,170,170),'glove':(250,246,240),'boot':(10,150,170),'sole':(240,225,210),'metal':(170,175,205),'glass':(255,190,40),'mouth':(150,40,50),'strap':(86,56,56)}
def shaded(model,w,h,ox,oy,scale,ss=2):          # full colour picture of a model, and how much of each dot it covers
    HH,WW=h*ss,w*ss; X=((np.arange(WW)+.5)/ss-w/2)/scale+ox; Y=(h-(np.arange(HH)+.5)/ss)/scale+oy; p=np.stack([np.tile(X,HH),np.repeat(Y,WW),np.full(WW*HH,60.)],-1); on=np.arange(WW*HH); hit=np.zeros(WW*HH,bool)
    for _ in range(90):
        d=model.dist(p[on]); p[on,2]-=np.maximum(d,.004)*.9; done=d<.01; hit[on[done]]=1; on=on[~done&(p[on,2]>-60)]
        if not len(on): break
    ix=np.flatnonzero(hit); q=p[ix]; base,part=model.dist(q,True); e=.03; n=np.stack([model.dist(q+e*a)-base for a in np.eye(3)],-1); n/=np.linalg.norm(n,axis=-1,keepdims=True)+1e-9
    occ=np.clip(sum(np.clip(model.dist(q+n*k)/k,0,1) for k in(.6,1.8,4.))/3,0,1); key=np.array([.62,.42,.66]); key/=np.linalg.norm(key); sh=np.ones(len(ix)); t=.5
    for _ in range(14): d=model.dist(q+n*.1+key*t); sh=np.minimum(sh,np.clip(5*d/t,0,1)); t+=1.1
    col=np.zeros((len(ix),3)); gl=np.zeros(len(ix))
    for i,(f,m,pt,c,r,k) in enumerate(model.parts):
        s=part==i
        if s.any():
            names=pt(q[s]) if pt else np.full(s.sum(),m); col[s]=[SKIN[x] for x in names]; gl[s]=[{'eye':.9,'nose':.6,'metal':.8,'glass':1.,'teal':.12}.get(x,.05) for x in names]
    fur=np.sin(q[:,0]*7+np.sin(q[:,1]*5)*2)*np.sin(q[:,1]*6+q[:,2]*5)*.05*(gl<.1); dif=np.clip(n@key,0,1)*sh; hem=n[:,1]*.5+.5; rim=np.clip(1-n[:,2],0,1)**2.6*np.clip(n[:,0]*.7+.5,0,1); hf=key+V(0,0,1); hf/=np.linalg.norm(hf); spec=np.clip(n@hf,0,1)**40*gl
    lin=(col/255)**2.2; amb=np.array([.30,.24,.46])*(.35+.65*hem)[:,None]*(.25+.75*occ)[:,None]; c=lin*(amb+dif[:,None]*np.array([1.35,1.02,.72])+fur[:,None])+rim[:,None]*np.array([1.,.45,.2])*.55*occ[:,None]+spec[:,None]*np.array([1.,.95,.8])
    im=np.zeros((WW*HH,3)); im[ix]=c; a=hit.astype(float); cell=lambda z,k: z.reshape(h,ss,w,ss,k).mean((1,3)); return cell(im,3),cell(a[:,None],1)
def scene():
    yy,xx=np.mgrid[0:H,0:W]/1.; rng=np.random.default_rng(3); y=yy/H; stops=np.array([(38,26,98),(110,42,130),(214,74,110),(255,140,80),(255,205,120)])/255.; p=np.clip(y/.72,0,.999)*4; i=p.astype(int); c=(stops[i]*(1-(p-i))[...,None]+stops[i+1 if False else np.minimum(i+1,4)]*(p-i)[...,None])**2.2
    d=np.hypot(xx-196,yy-92); c+=np.exp(-(d/52)**2)[...,None]*np.array([1.,.55,.2])*.75; c=np.where((d<19)[...,None],np.array([1.3,1.08,.62]),c)
    n=fractal(rng,256,160,3,7,5); band=np.clip((n-.5)*5,0,1)*np.clip(1.15-abs(y-.3)*3.2,0,1); c=c*(1-band[...,None]*.6)+band[...,None]*.6*np.array([1.,.42,.36])*(.35+.9*y)[...,None]
    for k,(base,amp,col) in enumerate(((112,20,(.30,.10,.26)),(126,14,(.16,.055,.18)),(140,9,(.05,.03,.10)))):
        r=np.random.default_rng(30+k); prof=fractal(r,256,8,4+3*k,1,5,ridge=k<2)[0]; top=base-amp*2*(prof-.35); m=np.clip(yy-top[None],0,1)[...,None]; c=c*(1-m)+m*(np.array(col)+np.clip(1-(yy-top[None])/26,0,1)[...,None]*np.array([.30,.09,.05])*(1-k*.3))
    for _ in range(26):          # fireflies
        x,yq,r=rng.uniform(0,W),rng.uniform(60,H),rng.uniform(1.,2.6); c+=np.exp(-(((xx-x)**2+(yy-yq)**2)/r**2))[...,None]*np.array([1.,.8,.3])*rng.uniform(.4,1.1)
    a=dict(yaw=-46,lean=6,head=2,headyaw=-8,y=0,arms=((-60,40),(-100,40)),tail=(205,-22,6),scarf=(188,10,18),mouth=.9,ears=2); f,al=shaded(hero.hero(**a),W,H,4.,8.2,5.1); c=c*(1-al)+f
    v=1-.35*(((xx-W/2)/W)**2+((yy-H/2)/H)**2)*2; return np.clip(c*v[...,None],0,1)**(1/2.2)
LV=np.array([0,1,2,3,4,5,6,7])*255/7
def variants(P):        # P: k x 3 of 0..7 -> normal, darker, lighter
    return np.concatenate([P*255/7,P*255/14,127.5+P*255/14])
def reduce(im,seed=1,rounds=14):
    """im: RGB 0..1. Returns palettes (4 x 15 x 3 of 0..7), tile -> palette, dot -> colour 1..15, dot -> 0 as is, 1 darker, 2 lighter."""
    rng=np.random.default_rng(seed); px=(im*255); T=px.reshape(H//8,8,W//8,8,3).transpose(0,2,1,3,4).reshape(-1,64,3); wt=np.array([.55,.77,.32]); n=len(T); mean=T.mean(1)*wt
    c=mean[rng.choice(n,4,False)]
    for _ in range(30): a=((mean[:,None]-c[None])**2).sum(-1).argmin(1); c=np.array([mean[a==k].mean(0) if (a==k).any() else mean[rng.integers(n)] for k in range(4)])
    P=[]
    for k in range(4): s=T[a==k].reshape(-1,3); P.append(np.clip(np.round(s[rng.choice(len(s),15)]/255*7),0,7))
    fixed={0:[(1,(1,0,1)),(12,(6,7,7)),(15,(7,7,7))]}          # the lettering's
    def pin(P):
        for k,l in fixed.items():
            for i,v in l: P[k][i-1]=v
        return P
    P=pin(P)
    for r in range(rounds):
        err=np.zeros((n,4)); pick=[]
        for k in range(4): v=variants(P[k]); d=(((T[:,:,None]-v[None,None])*wt)**2).sum(-1); pick.append(d.argmin(-1)); err[:,k]=d.min(-1).sum(1)
        a=err.argmin(1)
        for k in range(4):
            t=T[a==k].reshape(-1,3); q=pick[k][a==k].ravel(); 
            for i in range(15):       # best colour for the dots that use it, undone by how they use it
                w0,w1,w2=t[q==i],t[q==i+15],t[q==i+30]; m=len(w0)+len(w1)+len(w2)
                if m<6: 
                    if r<rounds-3 and len(t): e=(((t[:,None]-variants(P[k])[None])*wt)**2).sum(-1).min(1); P[k][i]=np.clip(np.round(t[rng.choice(len(t),p=e/e.sum())]/255*7),0,7)
                    continue
                num=(w0*7/255).sum(0)+(w1*7/255).sum(0)*.5+((w2-127.5)*7/255).sum(0)*.5; den=len(w0)+.25*(len(w1)+len(w2)); P[k][i]=np.clip(np.round(num/den),0,7)
        P=pin(P)
    idx=np.zeros((H,W),int); mode=np.zeros((H,W),int); e=px.copy(); V4=[variants(p) for p in P]; A=a.reshape(H//8,W//8)      # spread the error to the neighbours, half strength
    for y in range(H):
        for x in range(W):
            v=V4[A[y>>3,x>>3]]; d=(((e[y,x]-v)*wt)**2).sum(-1); b=d.argmin(); idx[y,x]=b%15+1; mode[y,x]=b//15; r=(e[y,x]-v[b])*.6; r=np.clip(r,-24,24)
            if x+1<W: e[y,x+1]+=r*7/16
            if y+1<H:
                e[y+1,x]+=r*5/16
                if x: e[y+1,x-1]+=r*3/16
                if x+1<W: e[y+1,x+1]+=r/16
    return np.array(P).astype(int),A,idx,mode
def show(P,A,idx,mode): return np.stack([variants(p) for p in P])[np.kron(A,np.ones((8,8),int)),idx-1+mode*15]
if __name__=='__main__':
    import sys; from PIL import Image; im=scene(); r=reduce(im); o=show(*r); print(len(np.unique(o.reshape(-1,3),axis=0)),'colours'); q=np.concatenate([im*255,o],1).clip(0,255).astype('u1'); Image.fromarray(q).resize((q.shape[1]*3,q.shape[0]*3),0).save(sys.argv[1])
