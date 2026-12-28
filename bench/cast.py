# Everybody and everything else that moves: bugs, drones, coins, balls, the boss, the airship.
import numpy as np
from model import Model,render,rot,V,ID
PAL=[(0,0,0),(32,0,32),(64,0,96),(128,32,160),(192,64,224),(255,160,255),(64,64,96),(128,128,160),(192,224,255),(160,0,32),(255,64,32),(255,192,64),(64,160,0),(192,255,32),(255,255,255),(0,0,0)]
M={'shell':((2,3,3,4,5),0,.5,1),'dot':((2,),0,0,1),'steel':((6,6,7,8),0,.5,1),'dark':((1,6,6),0,.2,1),'eye':((9,10,11,11),.15,.6,1.5),'glow':((12,13,13,14),.2,.3,1.4),'white':((8,14),.2,0,1.3),'pupil':((1,),0,0,1.8),'blade':((7,8,14),.1,0,1)}
GOLD={'gold':((5,6,7,15,10),0,.7,1),'rim':((4,5,6,7),0,.4,1),'mark':((6,7,15),0,0,1.1)}
def bug(t,s=1.):      # six legs, a shell with a seam, one big eye
    m=Model(); w=2*np.pi*t; b=.5*np.sin(2*w)
    for i in range(3):
        for side in(-1,1):
            ph=w+(i%2)*np.pi+(side>0)*np.pi; f=V(-5+i*4.6+2.2*np.cos(ph),max(0,1.8*np.sin(ph))+.8,side*6.2); k=V(-4.+i*4,5.6+b,side*6); m.limb(V(-3.2+i*3,5.5+b,side*3),k,1.1,1.1,'dark'); m.limb(k,f,1.2,.9,'dark')
    def seam(q): return np.where((abs(q[:,2])<.09)|(q[:,1]<-.25),'dot','shell')
    m.ball((-1.4,8.+b,0),(8.2,6.8,7.),'shell',paint=seam); m.box((-.5,4.7+b,0),(6.6,1.2,5.4),'steel',round=1.)
    m.ball((6.6,7.2+b,0),(3.6,3.6,4.2),'steel'); m.ball((8.6,7.6+b,.6),(2.,2.3,2.4),'eye'); m.ball((10.3,7.8+b,1.),(.7,1.2,1.1),'pupil')
    for side in(-1,1): a=V(7,10.4+b,side*1.6); e=V(9.5+.8*np.sin(w+side),15.2+b,side*3); m.limb(a,e,.6,.5,'dark'); m.ball(e,1.3,'glow')
    return m.turn(rot('y',-32))
def drone(t):       # a round flyer under a turning blade
    m=Model(); w=2*np.pi*t; b=.5*np.sin(w); y=12.5+b
    def shell(q): return np.where(abs(q[:,1]+.05)<.14,'dot',np.where(q[:,1]<0,'steel','shell'))
    m.ball((0,y,0),(8.6,8.4,8.4),'shell',paint=shell); m.ring((6.2,y+.8,0),3.9,1.2,'steel',R=rot('y',90)); m.ball((6.6,y+.8,0),(2.6,3.5,3.5),'eye'); m.ball((8.9,y+.8,0),(.8,1.6,1.4),'pupil')
    m.limb((0,y+7,0),(0,y+11.5,0),1.3,1.,'dark'); a=np.pi*t; d=V(np.cos(a),0,np.sin(a)); m.limb(V(0,y+12,0)-d*11,V(0,y+12,0)+d*11,.85,.85,'blade'); m.ball((0,y+12.4,0),1.8,'eye')
    for s in(-1,1): m.limb((-1,y-7,s*4),(-2.5-.5*b,y-10.6,s*4.6),1.2,.9,'dark'); m.ball((-2.5-.5*b,y-11,s*4.6),1.5,'glow'); m.ball((-6.8,y-1,s*3.4),(2.4,1.9,1.9),'dark')
    return m.turn(rot('y',-38))
def coin(k,n=4):
    m=Model(); R=rot('y',180*k/n)
    def face(q): r=np.hypot(q[:,0],q[:,1]); return np.where(r>5.2,'rim',np.where((abs(q[:,0])<1.)&(abs(q[:,1])<3.2),'rim','gold'))
    f=lambda p: np.maximum(np.hypot(((p-V(0,7.5,0))@R)[...,0],((p-V(0,7.5,0))@R)[...,1])-6.6,abs(((p-V(0,7.5,0))@R)[...,2])-1.1)
    return m.add(f,'gold',(0,7.5,0),7,lambda p: face((p-V(0,7.5,0))@R))
def ball(r,mats,cols=8,rows=6,turn=20):  # beach ball in two colours
    m=Model(); R=rot('z',18)@rot('y',turn)
    def pt(q): a=np.arctan2(q[:,0],q[:,2]); return np.where((np.floor(a*cols/2/np.pi+100)%2==0)&(abs(q[:,1])<.93),mats[0],mats[1])
    return m.ball((0,r,0),r,mats[0],R=R,paint=pt)
def boss(t):        # core of the last machine, 128 x 64: an eye in a ring of turning teeth between two engines
    m=Model(); y=32
    for s in(-1,1):
        m.limb((s*20,y,-4),(s*46,y,-4),11,13,'shell'); m.ball((s*51,y,-2),(9.5,15,14),'steel'); m.ring((s*47,y,-3),13.8,2.2,'dark',R=rot('y',90))
        for k in range(6): a=np.pi*2*(k+t)/6; m.ball((s*59,y+9*np.sin(a),9*np.cos(a)),2.6,'glow')
        m.box((s*33,y+15*1.,-2),(9,3.2,6),'steel',round=1.4); m.box((s*33,y-15,-2),(9,3.2,6),'steel',round=1.4)
    m.ball((0,y,0),(25,25,18),'steel')
    for k in range(12): a=np.pi*2*(k+3*t)/12; m.box((26*np.cos(a),y+26*np.sin(a),0),(4.6,3.4,5),'eye' if k%3==0 else 'dark',R=rot('z',np.degrees(a)),round=.8)
    m.ring((0,y,9),18.5,3.4,'shell'); p=V(5*np.sin(2*np.pi*t),y+2.5*np.sin(4*np.pi*t),0)
    m.ball((0,y,8),(15.5,15.5,11),'white'); m.ball(p+V(0,0,16.5),(8.4,8.4,4.5),'eye'); m.ball(p+V(0,0,20.2),(3.4,4.8,1.8),'pupil'); m.ball(p+V(-3,3.4,20.6),(1.7,1.7,1.),'white')
    return m
SHIPPAL=[(0,0,0),(32,0,32),(64,32,32),(128,64,32),(192,96,32),(255,160,64),(255,224,160),(64,64,96),(96,96,160),(160,160,224),(224,255,255),(160,32,32),(224,64,64),(255,192,32),(255,255,160),(255,255,255)]
SHIP={'wood':((2,3,4,4,5),0,.1,1),'plank':((2,3,3,4),0,0,1),'deck':((4,5,6),0.1,0,1),'steel':((7,8,8,9,10),0,.6,1),'red':((11,11,12,12,5),0,.5,1),'win':((13,14,15),.2,0,1.6),'dark':((1,7,7,8),0,.2,1),'gold':((3,4,13,14),0,.6,1.2)}
def ship():         # a flying galleon, 256 x 88, deck at 52
    m=Model()
    def hull(q): return np.where(np.floor(q[:,1]*7+50)%2==0,'plank','wood')
    f=lambda p: np.maximum(np.linalg.norm(np.stack([p[...,0]/104,np.minimum(p[...,1]-52-((p[...,0]/104)**2)*7,0)/40,p[...,2]/26],-1),axis=-1)-1,(p[...,1]-52-((p[...,0]/104)**2)*7)/40)*26
    m.add(f,'wood',(0,40,0),110,lambda p: np.where(p[:,1]>50+((p[:,0]/104)**2)*7,'deck',np.where(np.floor((p[:,1]-((p[:,0]/104)**2)*7)/4)%2==0,'wood','plank')))
    for x in range(-90,91,12): y=52+((x/104)**2)*7; m.limb((x,y-1,24*np.sqrt(max(0,1-(x/108)**2))),(x,y+7,24*np.sqrt(max(0,1-(x/108)**2))),1.4,1.2,'gold')
    for x in range(-88,88,8): a=x+8; h=lambda q: V(q,60+((q/104)**2)*7,24*np.sqrt(max(0,1-(q/108)**2))); m.limb(h(x),h(a),1.3,1.3,'gold')
    for x in(-56,-34,-12,10,32,54): z=26*np.sqrt(max(0,1-(x/104)**2-(14/40)**2)); m.ring((x,38,z),5.2,1.7,'gold'); m.ball((x,38,z),(4.8,4.8,1.5),'win')
    for x in(-62,62): m.ball((x,14,14),(26,11,11),'red'); m.ring((x,14,14),11,1.6,'steel',R=rot('y',90)); m.limb((x,25,12),(x,34,12),3,4,'steel'); m.limb((x+26,14,14),(x+31,14,14),3,1.6,'dark')
    m.ball((104,60,0),(9,6,6),'gold'); m.limb((104,60,0),(121,68,0),3.4,1.2,'gold'); m.box((-99,66,0),(8,13,10),'red',round=3); m.box((-99,80,0),(10,2.4,12),'gold',round=1.5); m.ball((-99,68,10),(4,4.6,2),'win')
    return m
STONE={'rock':((2,3,3,4,5),0,.25,1),'crack':((1,2,2,3),0,0,1),'moss':((6,7,8),0,0,1),'band':((3,4,14,15),0,.6,1)}
def boulder(t):     # rolls towards the eye: a quarter turn, the marks repeat four times around
    m=Model(); R=rot('x',90*t)
    def pt(q): a=np.arctan2(q[:,1],q[:,2])*2/np.pi; u=a-np.floor(a); x=q[:,0]; return np.where(abs(x)>.86,'band',np.where((abs(x)<.5)&(abs(u-.5)<.3)&~((abs(x)<.36)&(abs(u-.5)<.2)),'band',np.where((np.sin(x*9+3*np.sin(u*2*np.pi))+np.sin(u*4*np.pi+x*5))>1.45,'crack',np.where(np.sin(u*2*np.pi+x*8)*np.cos(x*6)>.8,'moss','rock'))))
    return m.ball((0,31,0),31,'rock',R=R,paint=pt)
HOUSE={'roof':((2,13,13,4,5),0,.1,1),'roof2':((1,2,13,4),0,0,1),'wall':((3,4,5),0,0,1),'top':((10,11,12,15),0,.5,1)}
UP=np.array([-.5,.45,.75]); UP=UP/np.linalg.norm(UP)
def house(a):       # from above, turned by a degrees; four equal sides
    m=Model(); R=rot('z',a); T=R.T
    def f(p): q=p@T.T; w=np.maximum(abs(q[...,0]),abs(q[...,1])); return np.maximum(np.maximum(w-10.6,-1-q[...,2]),(w*.62+q[...,2]-8.4)*.85)
    def pt(p): q=p@T.T; w=np.maximum(abs(q[:,0]),abs(q[:,1])); return np.where(w<2.4,'top',np.where(np.floor(w/1.8)%2==0,'roof','roof2'))
    return m.add(f,'roof',(0,0,3),16,pt)
def plane(t):       # Reddy's two-winger from above, nose up
    m=Model(); m.limb((0,14,0),(0,-15,0),4.2,1.8,'fur'); m.box((0,5,3),(20,3.8,.9),'teal',round=.8); m.box((0,3.6,-3),(17,3.4,.8),'teal',round=.7); m.box((0,-14.5,.5),(7.6,2.4,.7),'teal',round=.6); m.box((0,-16,2.),(.7,3,2.4),'fur',round=.5)
    for s in(-1,1): m.ball((s*13,5,4),(2.8,2.8,.6),'cream'); m.limb((s*9,5,-3),(s*9,5,3),.7,.7,'metal')
    m.ball((0,-3.5,3.6),(3.9,3.7,3.9),'fur'); m.ball((-2.9,-4.6,6),(1.4,1.8,1.4),'cream'); m.ball((2.9,-4.6,6),(1.4,1.8,1.4),'cream'); m.limb((-2.6,-1.6,6),(2.6,-1.6,6),1.2,1.2,'glass'); m.ball((0,16.4,0),(2.2,2,2.2),'metal'); a=np.pi*t; m.limb((-9*np.cos(a),17.6,-9*np.sin(a)),(9*np.cos(a),17.6,9*np.sin(a)),.75,.75,'cream'); return m
if __name__=='__main__':
    import sys; from PIL import Image; import hero
    P=lambda a,p: np.where((a==0)[...,None],np.uint8([110,150,230]),np.array(p,'u1')[a]); pad=lambda a: np.pad(a,((0,96-a.shape[0]),(0,4)))
    row=[P(pad(render(bug(k/4),24,24,M,oy=-1)),PAL) for k in range(4)]+[P(pad(render(drone(k/4),24,32,M,oy=-1.5)),PAL) for k in range(4)]+[P(pad(render(coin(k),16,16,GOLD,oy=-.5)),hero.PAL) for k in range(4)]+[P(pad(render(ball(15.5,('gold','rim')),32,32,GOLD)),hero.PAL)]
    a=np.concatenate(row,1); b=np.concatenate([P(pad(render(boss(0),128,64,M)),PAL),P(pad(render(boss(.4),128,64,M)),PAL)],1); c=P(render(ship(),256,96,SHIP,ox=2,ss=3),SHIPPAL); w=max(a.shape[1],b.shape[1],c.shape[1]); f=lambda q: np.pad(q,((0,0),(0,w-q.shape[1]),(0,0)))
    im=np.concatenate([f(a),f(b),f(c)]).astype('u1'); Image.fromarray(im).resize((im.shape[1]*3,im.shape[0]*3),0).save(sys.argv[1])
