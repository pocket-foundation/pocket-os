# SPDX-License-Identifier: AGPL-3.0-only
# Makes the pictures of "Check the controls" (frontend/assets/controls, drawn by settings_check_draw.c).
# Run: python3 scripts/gen-controls.py [small stick deck glow]   (numpy, Pillow; some minutes)
# Signed distance shapes, one light, soft shadow. Pictures only, no 3D on the handheld.
import numpy as np, sys, os
from PIL import Image
from multiprocessing import Pool
K=.42                       # how much of the front walls is seen: a point z px high is drawn K*z px higher
N=lambda v:np.array(v,np.float32)/np.linalg.norm(v)
L=N([-.42,-.62,.95]); V=N([0,K,1]); F=np.float32
def srgb(h): c=np.array([int(h[i:i+2],16)/255 for i in (0,2,4)],F); return np.where(c<=.04045,c/12.92,((c+.055)/1.055)**2.4).astype(F)
def disc(r,z,R,h,rd):
    a=r-(R-rd); b=np.abs(z)-(h-rd); return np.hypot(np.maximum(a,0),np.maximum(b,0))+np.minimum(np.maximum(a,b),0)-rd
def box(x,y,z,w,d,h,rc,rd):  # rounded corners rc in plan, rd on the edges
    qx=np.abs(x)-(w-rc); qy=np.abs(y)-(d-rc); p=np.hypot(np.maximum(qx,0),np.maximum(qy,0))+np.minimum(np.maximum(qx,qy),0)-rc
    a=p+rd; b=np.abs(z)-(h-rd); return np.hypot(np.maximum(a,0),np.maximum(b,0))+np.minimum(np.maximum(a,b),0)-rd
def smax(a,b,k): h=np.maximum(k-np.abs(a-b),0)/k; return np.maximum(a,b)+h*h*k*.25
def smin(a,b,k): return -smax(-a,-b,k)
def ball(x,y,z,R): return np.sqrt(x*x+y*y+z*z)-R
def shade(sdf,alb,rough,W,H,ox,oy,ss=3,ztop=70,zbot=0,floor=True,spec=1.,steps=56,shadow=.62,albf=None):
    w,h=W*ss,H*ss
    sx,sy=np.meshgrid((np.arange(w,dtype=F)+.5)/ss-ox,(np.arange(h,dtype=F)+.5)/ss-oy)
    sx=sx.ravel(); sy=sy.ravel(); z=np.full_like(sx,ztop); ln=float(np.sqrt(1+K*K)); hit=np.zeros(sx.shape,bool)
    for i in range(steps):
        d=sdf(sx,sy+K*z,z); hit=d<.06; z=np.where(hit,z,z-np.clip(d*.86,.02,30)/ln)
        z=np.maximum(z,zbot-1)
    y=sy+K*z; hit=(sdf(sx,y,z)<.5)&(z>zbot)
    x=sx; y=np.where(hit,y,sy+K*zbot); z=np.where(hit,z,zbot).astype(F)
    e=.35; g=[sdf(x+e*a,y+e*b,z+e*c)*1. for a,b,c in((1,-1,-1),(-1,-1,1),(-1,1,-1),(1,1,1))]
    nx=g[0]-g[1]-g[2]+g[3]; ny=-g[0]-g[1]+g[2]+g[3]; nz=-g[0]+g[1]-g[2]+g[3]
    q=np.sqrt(nx*nx+ny*ny+nz*nz)+1e-6; nx=np.where(hit,nx/q,0);ny=np.where(hit,ny/q,0);nz=np.where(hit,nz/q,1)
    ao=np.zeros_like(x); 
    for i,s in enumerate((2,6,13,24)): ao+=np.clip(s-sdf(x+nx*s,y+ny*s,z+nz*s),0,s)/s*(.42,.3,.22,.16)[i]
    ao=np.clip(1-ao,0,1)
    sh=np.ones_like(x); t=np.full_like(x,1.6)
    for i in range(22):
        d=sdf(x+nx*.8+L[0]*t,y+ny*.8+L[1]*t,z+nz*.8+L[2]*t); sh=np.minimum(sh,np.clip(.5+5.2*d/t*.5,0,1)); t+=np.clip(d,1.2,9)
    sh=sh*sh*(3-2*sh)
    nl=np.clip(nx*L[0]+ny*L[1]+nz*L[2],0,1); nv=np.clip(nx*V[0]+ny*V[1]+nz*V[2],0.02,1)
    Hh=N(L+V); nh=np.clip(nx*Hh[0]+ny*Hh[1]+nz*Hh[2],0,1); a2=rough**4
    ggx=a2/(np.pi*(nh*nh*(a2-1)+1)**2)*.25
    fr=.04+.96*(1-nv)**5
    # reflection of a large soft window above the player
    rx=2*nv*nx-V[0]; ry=2*nv*ny-V[1]; rz=2*nv*nz-V[2]
    sft=lambda v,a,b:np.clip((v-a)/(b-a),0,1)
    win=sft(-ry,.05,.05+.9*rough+.1)*sft(rz,.0,.5)*(1-sft(np.abs(rx+.12),.35,.35+.6*rough+.1))
    sky=.5+.5*nz-.18*ny
    A=np.array(alb,F)[:,None] if albf is None else albf(x,y,z,nx,ny,nz)
    warm=np.array([1.04,1.,.95],F)[:,None]; cool=np.array([.93,.98,1.1],F)[:,None]
    c=A*(nl*sh*1.12*warm+sky*ao*.36*cool)+spec*(ggx*nl*sh*.34*warm+(fr*.5+.03)*win*ao*(.35+.65*sh)*.85)
    al=np.where(hit,1.,(1-(sh*.72+.28)*(.35+.65*ao))*shadow/.62 if floor else 0.).astype(F)
    c=np.where(hit,c,0)
    c=c/(1+c*.18); c=np.clip(c,0,1); c=np.where(c<=.0031308,c*12.92,1.055*c**(1/2.4)-.055)
    pm=np.concatenate([c*al,al[None]],0).reshape(4,h,w).reshape(4,H,ss,W,ss).mean((2,4))
    rgb=np.where(pm[3]>1e-4,pm[:3]/np.maximum(pm[3],1e-4),0)
    return np.clip(np.concatenate([rgb,pm[3:]],0),0,1).transpose(1,2,0)
OUT=os.path.join(os.path.dirname(os.path.abspath(__file__)),'../frontend/assets/controls')
def save(n,a): Image.fromarray((a*255+.5).astype(np.uint8),'RGBA').save(f'{OUT}/{n}.png',optimize=True)
def sheets(atlas):   # the tilts of the stick that exist, row by row, 16 a picture (core/pic_file.c takes sides up to 1024)
    t=[atlas[(j+G)*CH:(j+G+1)*CH,(i+G)*CW:(i+G+1)*CW] for j in range(-G,G+1) for i in range(-G,G+1) if (i,j) in capgrid()]
    for k in range(0,len(t),16):
        o=np.zeros((CH*4,CW*4,4),F)
        for n,a in enumerate(t[k:k+16]): o[n//4*CH:(n//4+1)*CH,n%4*CW:(n%4+1)*CW]=a
        save(f'cap{k//16}',o)
DARK=srgb('4a4b54'); LIGHT=srgb('d9d2c4'); CORAL=srgb('d4452b'); GREEN=srgb('3f9a39'); CAPC=srgb('c4bcad')
# --- stick cap: turned round a pivot 50 px under the deck
CW,CH,PZ,LEN,TM=208,208,-50,82,np.radians(21.5)
def cap(tx,ty):
    m=np.hypot(tx,ty); th=m*TM; ax=(tx/m,ty/m) if m>1e-6 else (1.,0.); ct,st=np.cos(th),np.sin(th)
    def f(x,y,z):
        zz=z-PZ; a=x*ax[0]+y*ax[1]; b=-x*ax[1]+y*ax[0]
        a,zz=a*ct-zz*st,a*st+zz*ct                      # back to the upright stick
        r=np.hypot(a,b); lx=a*ax[0]-b*ax[1]; ly=a*ax[1]+b*ax[0]; z0=zz-LEN
        ang=np.arctan2(ly,lx); rib=.55*np.cos(ang*56)*np.clip((r-66)/4,0,1)*np.clip((7-np.abs(z0+1))/3,0,1)
        d=disc(r,z0,74,12,9.5)+rib
        S=250.; d=smax(d,-(np.sqrt(r*r+(z0-12-S+6.6)**2)-S),5)
        c,s=abs(np.cos(np.pi/4)),1; u=np.abs(lx)*.7071+np.abs(ly)*.7071; w=np.abs(np.abs(lx)-np.abs(ly))*.7071
        d=smin(d,np.sqrt((u-50)**2+w**2+(z0-6.5)**2)-3.6,3)
        return smin(d,disc(r,z0+26,25-np.clip(z0+26,-20,20)*-.25,22,4),8)
    return f
G=5
def capjob(ij):
    i,j=ij; m=np.hypot(i,j)/G; s=min(1,1/m) if m>0 else 1
    a=shade(cap(i/G*s,j/G*s),CAPC,.5,CW,CH,CW/2,CH/2+0,ss=3,ztop=62,zbot=-49,floor=False,spec=.8)
    return ij,a
def capgrid(): return [(i,j) for j in range(-G,G+1) for i in range(-G,G+1) if np.hypot(i,j)<=G+.75]
def stick():
    P=capgrid(); atlas=np.zeros((CH*(2*G+1),CW*(2*G+1),4),F)
    with Pool(8) as p:
        for (i,j),a in p.imap_unordered(capjob,P): atlas[(j+G)*CH:(j+G+1)*CH,(i+G)*CW:(i+G+1)*CW]=a
    sheets(atlas)
    # shadow of the upright stick on the deck, and in the well
    a=shade(cap(0,0),CAPC,.5,280,280,140,140,ss=2,ztop=62,zbot=-4); full=a.copy()
    r=shadow_only(cap(0,0),280,280,140,140,-4); save('capsh',r); print('caps',len(P))
def shadow_only(sdf,W,H,ox,oy,zb):
    x,y=np.meshgrid(np.arange(W,dtype=F)+.5-ox,np.arange(H,dtype=F)+.5-oy); y=y+K*zb; z=np.full_like(x,zb)
    s=np.zeros_like(x); M=0
    for da in np.linspace(-.13,.13,7):
        for db in np.linspace(-.13,.13,7):
            l=N([L[0]+da,L[1]+db,L[2]]); hit=np.zeros(x.shape,bool); t=np.full_like(x,2.)
            for i in range(26):
                d=sdf(x+l[0]*t,y+l[1]*t,z+l[2]*t); hit|=d<.3; t+=np.clip(d,1.,12)
            s+=hit; M+=1
    out=np.zeros((H,W,4),F); out[...,3]=s/M*.62; return out
def rbut(R,h,z,dish=1.6):
    def f(x,y,zz):
        r=np.hypot(x,y); d=disc(r,zz-z+h,R,h,5.5); S=R*R/(2*dish)*.8
        return smax(d,-(np.sqrt(r*r+(zz-z-S+dish)**2)-S),4)
    return f
def dpad(tx,ty,z=17):
    m=np.hypot(tx,ty); th=m*np.radians(4.2); ax=(tx/m,ty/m) if m else (1.,0.); ct,st=np.cos(th),np.sin(th)
    def f(x,y,zz):
        a=x*ax[0]+y*ax[1]; b=-x*ax[1]+y*ax[0]; q=zz+6-(-2 if m else 0); a,q=a*ct-q*st,a*st+q*ct; lx=a*ax[0]-b*ax[1]; ly=a*ax[1]+b*ax[0]; q=q-6
        d=smin(box(lx,ly,q-z+18,93,32,18,9,5.5),box(lx,ly,q-z+18,32,93,18,9,5.5),7)
        r=np.hypot(lx,ly); S=560.; d=smax(d,-(np.sqrt(r*r+(q-z-S+7.2)**2)-S),4)      # tips stand higher than the middle
        return smax(d,-(np.sqrt(r*r+(q-z-30+10.6)**2)-30),3)                             # thumb dimple
    return f
def bx(w,d,z,rc,rd=6,h=14): return lambda x,y,q:box(x,y,q-z+h,w,d,h,rc,rd)
def small():
    J=[]
    for s,z in(('up',19),('dn',6)):
        for n,c in(('dark',DARK),('light',LIGHT),('coral',CORAL),('green',GREEN)): J.append((f'round-{n}-{s}',rbut(41,14,z),c,.42,116,120,58,56))
        for n,c in(('dark',DARK),('light',LIGHT)):
            J.append((f'small-{n}-{s}',rbut(23,10,z*.62,1.2),c,.45,72,76,36,35))
            J.append((f'sh1-{n}-{s}',bx(76,27,z*.8,13),c,.45,176,80,88,40)); J.append((f'sh2-{n}-{s}',bx(55,27,z*.8,13),c,.45,134,80,67,40))
            J.append((f'side-{n}',bx(20,31,14,12),c,.45,60,84,30,42)) if s=='up' else 0
            J.append((f'home-{n}',bx(20,36,14,12),c,.45,60,94,30,47)) if s=='up' else 0
        J.append((f'pill-dark-{s}',bx(42,13,z*.55,13,5),DARK*.9,.4,112,56,56,28)); 
    for n,c in(('dark',DARK),('light',LIGHT)): J.append((f'knob-{n}',bx(20,15,14,9),c,.45,60,52,30,26))
    for n,f,c,ro,W,H,ox,oy in J: save(n,shade(f,c,ro,W,H,ox,oy,ss=4,ztop=26,spec=.42 if 'dark' in n else .3 if 'coral' in n or 'green' in n else .6))
    for j in(-1,0,1):
        for i in(-1,0,1):
            for n,c in(('dark',DARK),('light',LIGHT)): save(f'dpad-{n}-{i}{j}',shade(dpad(i,j),c,.45,236,240,118,116,ss=3,ztop=32,spec=.42 if n=='dark' else .6))
LAY=dict(shell=[40,132,944,568],stick=[[232,508],[792,508]],dpad=[186,254],abxy=[838,254],off=64,f=[[454,174],[570,174]],keys=[[434,626],[512,626],[590,626]],
  vol=[[34,186],[34,254]],home=[34,344],sw=[990,196],power=[990,316],sh=[[164,112],[300,112],[724,112],[860,112]])
def deck():
    X0,Y0,W0,H0=LAY['shell']; cx,cy=X0+W0/2,Y0+H0/2; WR=100
    def f(x,y,z):
        d=box(x-cx,y-cy,z+60,W0/2,H0/2,60,46,9)
        for sx,sy in LAY['stick']:
            r=np.hypot(x-sx,y-sy); d=smax(d,-disc(r,z,WR+11,3,1.2),1.5)      # step the light ring lies in
            d=smax(d,-disc(r,z,WR,36,2),2); d=np.minimum(d,np.maximum(np.sqrt(r*r+(z+66)**2)-58,z+2))
        bx_,by_=LAY['abxy']; o=LAY['off']
        for a,b in((0,-o),(o,0),(0,o),(-o,0)): d=smax(d,-disc(np.hypot(x-bx_-a,y-by_-b),z,44.5,9,1.5),2.5)
        for a,b in LAY['keys']: d=smax(d,-disc(np.hypot(x-a,y-b),z,26,8,1.5),2)
        for a,b in LAY['f']: d=smax(d,-box(x-a,y-b,z,45,16,8,16,1.5),2)
        a,b=LAY['dpad']; q=np.minimum(box(x-a,y-b,z,97,36,8,12,1.5),box(x-a,y-b,z,36,97,8,12,1.5)); d=smax(d,-q,2.5)
        for s in(0,1):                                                               # speaker slots
            for i in range(3): 
                for j in range(2): d=smax(d,-disc(np.hypot(x-(63+i*12 if s==0 else 937+i*12),y-(634+j*12)),z,3.1,5,.5),1)
        return d
    def alb(x,y,z,nx,ny,nz):
        A=np.repeat(srgb('1f1f24')[:,None],x.size,1); g=np.random.default_rng(3).normal(0,.045,x.size).astype(F); A=A*(1+g)
        for sx,sy in LAY['stick']:
            r=np.hypot(x-sx,y-sy); A=np.where((r<WR+.5)&(z<-2.6),srgb('24262f')[:,None],A); A=np.where((r>WR+.5)&(r<WR+10.6)&(z<-1.2),srgb('6d6a70')[:,None],A)
        return A
    # in bands to keep the memory small
    out=np.zeros((768,1024,4),F); B=48
    with Pool(8) as p: pass
    for y in range(0,768,B): out[y:y+B]=shade(f,[1,1,1],.62,1024,B,0,-y,ss=3,ztop=2,zbot=-75,floor=False,spec=.1,steps=70,albf=alb)
    yy=np.linspace(0,1,768,dtype=F)[:,None,None]; out[...,:3]*=(1.07-.2*yy); save('deck',np.clip(out,0,1))
def glow():
    y,x=np.mgrid[0:280,0:280].astype(F)+.5; r=np.hypot(x-140,y-140); c=srgb('ff6a4c')**(1/2.2)
    core=np.clip(1.2-np.abs(r-105.5)/5.2,0,1); core=core*core*(3-2*core); hal=np.exp(-np.clip(np.abs(r-105.5)-3,0,99)/11)*.42*np.where(r<105,1.25,1)
    o=np.zeros((280,280,4),F); a=np.clip(core+hal,0,1); hot=np.clip(core*1.0,0,1)[...,None]; o[...,:3]=c*(1-hot*.0)+hot*np.array([.0,.17,.13]); o[...,3]=a; save('ring',np.clip(o,0,1))
    y,x=np.mgrid[0:72,0:136].astype(F)+.5; d=np.hypot(np.maximum(np.abs(x-68)-29,0),y-36); 
    a=np.exp(-np.clip(d-12,0,99)/8)*.5; o=np.zeros((72,136,4),F); o[...,:3]=c; o[...,3]=np.where(d<13,.5,a); save('pillglow',o)
    # lit pill, up and down
    for s,z in(('up',19),('dn',6)):
        q=shade(bx(42,13,z*.55,13,5),srgb('ff8468'),.4,112,56,56,28,ss=4,ztop=26); m=q[...,3]>.98; q[...,:3]=np.where(m[...,None],np.clip(q[...,:3]*.45+np.array([1,.56,.45])*.62,0,1),q[...,:3]); save(f'pill-light-{s}',q)
if __name__=='__main__':
    for n in sys.argv[1:] or ['small','stick','deck','glow']: globals()[n]()
