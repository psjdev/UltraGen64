# Reddy, the red panda who runs the tests: the model, its poses, and its colours.
import numpy as np
from model import Model,render,rot,V,ID
PAL=[(0,0,0),(32,0,32),(64,32,32),(128,64,64),(128,0,32),(192,32,0),(255,96,0),(255,160,64),(192,128,128),(255,224,192),(255,255,255),(0,64,96),(0,128,160),(0,224,192),(128,128,192),(255,224,0)]
MATS={'fur':((4,5,5,6,6,7),0,.0,1),'dark':((1,2,2,3),0,.1,1),'ring':((4,4,5),0,0,1),'buff':((5,6,7,7),.05,0,1),'cream':((8,9,9,10),.12,0,1.15),'nose':((1,),0,0,2),'eye':((1,),0,0,1.7),'glint':((10,),0,0,3),'lid':((4,),0,0,1.5),
      'teal':((11,12,12,13),0,.4,1.),'glove':((8,9,10,10),.1,0,1.1),'boot':((11,12,12,13),0,.5,1.),'sole':((8,9,10),.1,0,1.2),'metal':((2,14,14,10),0,.6,1.2),'glass':((6,7,15,15,15,15,10),-.12,.6,1.7),'mouth':((4,),0,0,1.5),'strap':((1,2,3),0,0,1)}
def d2(a): return V(np.cos(np.radians(a)),np.sin(np.radians(a)),0)      # 0 forward, 90 up, -90 down
REST=dict(x=0,y=0,lean=0,head=0,headyaw=0,legs=((-86,4,0),(-94,4,0)),arms=((-70,25),(-105,25)),tail=(200,-12,0),scarf=(195,10,0),blink=0,ears=0,mouth=0,squash=1,yaw=-34,spread=0)
def hero(**k):
    a={**REST,**k}; m=Model(); hip=V(a['x'],10.6+a['y'],0); up=d2(90-a['lean']); fw=d2(-a['lean']); chest=hip+up*6.6*a['squash']; neck=chest+up*2.6
    # tail: a chain that bends a little more at each joint
    ang,bend,wave=a['tail']; p=hip-fw*2.6+up*.4; r=[1.9,2.9,3.7,4.2,4.3,4.1,3.6,2.5]
    for i in range(7):
        q=p+d2(ang)*2.75; m.limb(p,q,r[i],r[i+1],'fur',paint=lambda u: np.where((u>.12)&(u<.62),'ring','buff')); p=q; ang+=(bend+wave*np.sin(i*1.1))*.87
    m.ball(p,2.8,'dark')
    # body
    m.limb(hip,chest,4.5,4.1,'fur'); m.ball((hip+chest)/2+fw*1.7,(3.4,5.,3.6),'cream',R=rot('z',-a['lean']))
    # legs: (thigh, knee, foot) far side first
    for side,(th,kn,ft) in zip((-1,1),a['legs']):
        h=hip+V(0,-.6,side*(2.5+a['spread'])); k=h+d2(th)*4.4; f=k+d2(th-kn)*4.2; m.limb(h,k,2.5,2.1,'dark'); m.limb(k,f,2.1,1.9,'dark'); R=rot('z',th-kn+90+ft)
        m.limb(f+R@V(0,1.1,0),f+R@V(0,.2,0),2.7,2.7,'boot'); m.ball(f+R@V(1.7,-.9,0),(4.,2.4,2.9),'boot',R=R); m.box(f+R@V(1.5,-2.5,0),(3.9,.95,2.7),'sole',R=R,round=.8)
    # arms: (upper, elbow)
    for side,(ua,el) in zip((-1,1),a['arms']):
        s=chest+up*.6+V(0,0,side*3.9); e=s+d2(ua)*4.1+V(0,0,side*.9); g=e+d2(ua+el)*3.8; m.limb(s,e,1.9,1.7,'dark'); m.limb(e,g,1.7,1.6,'dark'); m.ball(g+d2(ua+el)*1.6,2.75,'glove'); m.limb(g-d2(ua+el)*.3,g+d2(ua+el)*.2,2.3,2.3,'glove')
    # scarf
    m.ring(neck-up*.6,3.6,1.6,'teal',R=rot('z',-a['lean'])@rot('x',90),flat=1.2)
    ang,bend,wave=a['scarf']
    for z,l,ph in((-1.2,4,0.),(1.4,5,1.2)):
        p=neck-fw*3-up*.4+V(0,0,z); b=ang-(z*7)
        for i in range(l): q=p+d2(b+wave*np.sin(i*1.3+ph+a.get('flow',0)))*2.7; m.limb(p,q,1.25+.18*i,1.4+.18*i,'teal'); p=q; b+=bend
    # head
    H=rot('z',-a['lean']*.35+a['head'])@rot('y',a['headyaw']); c=neck+H@V(.8,7.2,0); at=lambda x,y,z: c+H@V(x,y,z)
    def face(q):        # white over the eyes and on the cheeks, the rest red
        x,y,z=q.T; z=abs(z); return np.where((x>.55)&(y>.22)&(y<.62)&(z>.2)&(z<.62)|(((x-.42)/.36)**2+((y+.24)/.34)**2<1)&(z>.4)|(x>.2)&(y<-.6),'cream','fur')
    m.ball(c,(8.,7.4,8.4),'fur',R=H,paint=face)
    for s in(-1,1):
        m.ball(at(2.2,-2.6,s*5.6),(3.4,1.9,2.4),'cream',R=H@rot('y',-s*20)@rot('z',14)@rot('x',s*24),soft=.8)       # cheeks, flat
        E=H@rot('x',s*(15+a['ears']*.8))@rot('z',a['ears']*.6)@rot('y',-s*22); q=at(-.8,5.2,s*5.4); m.ear(q,5.8,3.7,1.7,'cream',R=E); m.ear(q+E@V(1.1,.3,0),3.7,2.2,1.1,'dark',R=E)
        m.limb(at(6.9,-1.6,s*4.),at(5.9,-4.4,s*3.5),1.1,1.3,'fur',soft=.9)        # the red stripe from the eye down
        if a['blink']: m.ball(at(6.9,-.1,s*3.4),(1.4,.55,1.7),'eye',R=H)
        else: m.ball(at(7.,.1,s*3.5),(1.3,2.5,1.7),'eye',R=H@rot('y',-s*22)); m.ball(at(8.,1.2,s*3.2+.4),(.8,.9,.8),'glint',R=H)
    m.limb(at(6.2,-3.,0),at(10.4,-3.1,0),3.,1.5,'cream'); m.ball(at(11.6,-2.5,0),(1.1,1.,1.35),'nose',R=H)
    if a['mouth']: m.ball(at(8.6,-4.9,0),(1.8,1.*a['mouth'],1.5),'mouth',R=H)
    # goggles, pushed up: the strap ends at the lenses, which stand out in front of everything else
    m.ring(at(-.6,4.,0),7.6,.9,'strap',R=H@rot('z',7)@rot('x',90),flat=1.3,upto=4.6)
    m.limb(at(6.8,5.8,-1.2),at(6.8,5.8,1.2),.8,.8,'metal')
    for s in(-1,1): G=H@rot('y',-s*24)@rot('z',26); q=at(5.7,5.9,s*3.4); m.ball(q,(1.7,2.9,3.1),'metal',R=G); m.ball(q+G@V(1.,0,0),(1.2,2.1,2.3),'glass',R=G)
    if a.get('spin'): m.turn(rot('z',a['spin']),hip+up*6)
    return m.turn(rot('y',a['yaw']),(a['x'],0,0))
def run(t,fast=1):      # t: 0..1, one stride
    w=2*np.pi*t; legs=[]; arms=[]
    for ph in(np.pi,0):
        s,c=np.sin(w+ph),np.cos(w+ph); th=-84+50*s; kn=16+78*max(0,c)**.8*(1 if c>0 else 0)+14*max(0,-s); legs.append((th,kn,-12*s-28*max(0,c)+6)); arms.append((-92-62*s,78+18*s))
    bob=1.5*np.cos(2*w+.5)
    return dict(y=.6+bob,lean=17,head=6+3*np.sin(2*w),legs=legs,arms=arms,tail=(178+7*np.sin(2*w),4*np.sin(w*2+1),9),scarf=(176,3,20),flow=-2*w,yaw=-30,ears=-14+5*np.sin(2*w))
def tuck(k): return dict(y=3,lean=38,head=26,legs=((-8,128,20),(2,132,20)),arms=((-52,70),(-46,74)),tail=(238,24,4),scarf=(196,16,10),spin=-k*45-20,yaw=-30)
def frames():       # every picture of the 48 x 48 hero, in the order main.c knows
    s=np.sin; F=[]; W=2*np.pi
    for i in range(8): t=W*i/8; F.append(dict(y=.35*s(t)-.2,lean=2,head=1.5*s(t+.6),arms=((-74+4*s(t),28),(-104-3*s(t),30)),tail=(196+4*s(t),-11+2*s(t+1),3),scarf=(202+4*s(t-1),9,7),blink=i==5,flow=t,ears=3*s(t)))
    F+=[run(i/12) for i in range(12)]
    F+=[dict(y=2.5,lean=10,head=10,legs=((-38,86,-20),(-104,34,-34)),arms=((62,22),(-140,40)),tail=(222,-6,6),scarf=(214,8,10),yaw=-32,ears=-12,mouth=1),dict(y=2.5,lean=14,head=8,legs=((-24,100,-10),(-92,50,-30)),arms=((48,30),(-150,50)),tail=(216,2,6),scarf=(208,8,12),yaw=-32,ears=-10,mouth=1)]
    F+=[tuck(k) for k in range(8)]
    F+=[dict(y=2,lean=4,head=-6,legs=((-58,44,8+4*k),(-112,28,-10)),arms=((28+14*k,24),(152-14*k,-20)),tail=(150-8*k,-6,7),scarf=(140-8*k,-8,12),flow=k*2,yaw=-32,ears=12,mouth=1) for k in(0,1)]
    F.append(dict(y=-1.6,lean=-20,head=10,legs=((-48,12,38),(-92,62,-6)),arms=((10,30),(-150,40)),tail=(168,16,4),scarf=(30,-10,12),yaw=-30,ears=14))
    F.append(dict(y=2,lean=-26,head=-12,legs=((-30,30,10),(-64,60,10)),arms=((40,-30),(120,30)),tail=(210,20,8),scarf=(150,10,16),yaw=-30,blink=1,mouth=1.6))
    for i in range(6): t=W*i/6; F.append(dict(y=1.6*abs(s(t/2+.4)),lean=0,head=4*s(t),legs=((-80,8,2),(-100,8,-2)),arms=((78+16*s(t),14),(102-16*s(t),-14)),tail=(196+10*s(t),-14,5),scarf=(204,8,10),flow=t,mouth=1.5,yaw=-52,ears=5*s(t)))
    for i in range(8): p=run(i/8); p.update(yaw=112,lean=12,head=4,tail=(205+6*s(W*i/8),-16,9*s(W*i/8)),scarf=(186,-3,14)); F.append(p)
    for i in range(8): p=run(i/8); p.update(yaw=-80,lean=8,head=0,mouth=1.7,tail=(150+8*s(W*i/8),8,14*s(W*i/8)),scarf=(150,8,18),ears=16); F.append(p)
    return F
