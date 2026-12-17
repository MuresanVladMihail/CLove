"""Rebuild the GLB library (metres, Y-up), collider list and synthetic sounds.
Run with Python 3 and Pillow. No asset pipeline or Python is needed at runtime.
"""
from collections import defaultdict
from math import *
from pathlib import Path
from PIL import Image, ImageDraw
from random import Random
import struct, wave

root = Path(__file__).resolve().parent
rng = Random(107)
rnd = rng.uniform
tau = 2*pi
meshes = defaultdict(lambda: defaultdict(list))
textures = {}
walls = []
name = "island"

def clamp(x):
    return min(255, max(0, round(x)))

def noise(w,h,cols,rows):
    # Tile the lattice before interpolation, so repeats have a continuous seam.
    im=Image.new("L",(cols,rows))
    im.putdata([rng.randrange(256) for _ in range(cols*rows)])
    tiled=Image.new("L",(cols*3,rows*3))
    for x in range(3):
        for y in range(3):
            tiled.paste(im,(x*cols,y*rows))
    return tiled.resize((w*3,h*3),Image.Resampling.BICUBIC).crop((w,h,2*w,2*h))

def surface(n,base,levels):
    size=128
    layers=[(noise(size,size,x,y).tobytes(),weight) for x,y,weight in levels]
    out=Image.new("RGB",(size,size))
    pixels=[]
    for i in range(size*size):
        v=sum((field[i]-128)*power for field,power in layers)
        pixels.append(tuple(clamp(c+v) for c in base))
    out.putdata(pixels)
    textures[n]=out
    return ImageDraw.Draw(out)

surface("grit",(231,217,198),[(7,6,.23),(30,24,.15),(125,125,.29)])
surface("basalt",(224,216,212),[(3,9,.29),(8,31,.18),(65,40,.16),(125,125,.16)])
surface("lichen",(189,184,114),[(6,8,.35),(19,16,.22),(112,104,.32)])
surface("sea",(106,232,248),[(4,14,.22),(16,34,.22),(32,102,.16)])
# A few short crests in the tiled sea map. Their UVs drift with the waves.
foam_rng=Random(81)
d=ImageDraw.Draw(textures["sea"])
for i in range(108):
    x,y=foam_rng.randrange(118),foam_rng.randrange(124)
    d.line([(x,y),(x+3,y+1),(x+6,y),(x+8,y+1)],fill=(216,255,255))
# Soft contact on sand or metal. The renderer blends RGBA over the ground.
shade=Image.new("RGBA",(64,64))
shade.putdata([(18,22,37,clamp(154*max(0,min(1,(1-hypot(x-31.5,y-31.5)/31)*2.5))))
               for y in range(64) for x in range(64)])
textures["shadow"]=shade
d=surface("hull",(231,236,237),[(10,3,.07),(44,7,.083),(120,120,.092)])
d.rectangle((0,0,127,127),outline=(150,156,158))
d.line((1,1,126,1),fill=(255,255,255))
d.line((2,2,2,126),fill=(240,244,249))
d.line((125,2,125,126),fill=(184,189,193))
d.line((1,125,125,125),fill=(167,172,184))
for x in [9,104]:
    d.line((x,122,x+12,122),fill=(125,132,142),width=2)
for i in [5,122]:
    for j in [5,122]:
        d.rectangle((i,j,i+1,j+1),fill=(100,105,107))
d=surface("stripe",(242,235,216),[(8,20,.06),(124,125,.09)])
for i in range(-160,160,40):
    d.polygon([(i,0),(i+20,0),(i+148,128),(i+128,128)],(43,51,54))

def firmament():
    w,h=1536,768
    cloud=Image.blend(noise(w,h,17,26),noise(w,h,62,90),.32).tobytes()
    dust=noise(w,h,230,260).tobytes()
    sky=Image.new('RGB',(w,h))
    pixels=[]
    # Project directions onto a tilted planet and a ring plane. Bake the result
    # once into the sky texture, including the shadowed far side of the rings.
    for j in range(h):
        pitch=(.5-j/h)*pi
        t=max(0,min(1,pitch/.83))**.61
        col=(193-174*t,227-154*t,252-78*t)
        for i in range(w):
            k=j*w+i
            x=(i/w-.5)*tau+.467
            y=pitch-.332
            # Tangent plane around the planet, then rotate its equator.
            u=(x*.949*.924+y*.382)/.178
            v=(y*.924-x*.949*.382)/.178
            r=hypot(u,v)
            ring=hypot(u,v/.242)
            sky_color=col
            if r < 1:
                z=sqrt(1-r*r)
                # Curvature flattens bands towards the planet's limb.
                lat=v*.97-z*.242
                lat+=.012*sin(u*11+lat*16)+.0017*(cloud[k]-128)+.00032*(dust[k]-128)
                bands=sin(lat*16)*14+sin(lat*48)*11+sin(lat*72)*5+sin(lat*102)*4
                light=max(0,min(1,(z*.5+.32-.52*u+.42*v)*1.12))
                haze=max(0,1-z*2.7)
                base=(81+168*light+bands,105+97*light+bands,158+4*light+bands*.79)
                sky_color=tuple(c*(1-haze*.37)+s*haze*.37 for c,s in zip(base,col))
            if 1.18<ring<2.10 and (r>=1 or v<0):
                alpha=.38+.1*cos(50*ring)
                if 1.38<ring<1.78: alpha+=.39
                if 1.78<ring<1.84 or 1.88<ring<1.92: alpha*=.08
                if 1.25<ring<1.34: alpha*=.28
                if ring<1.38: alpha*=.36
                if ring>2: alpha*=.42
                if u>0 and v>0: alpha*=.7
                sky_color=tuple(a*(1-alpha)+b*alpha for a,b in zip(sky_color,(255,232,208)))
            m=hypot(x-.319,y+.159)/.022
            if m<1:
                sky_color=(242-76*m*m,240-50*m*m,232-12*m*m)
            a=min(.86,max(0,(cloud[k]+dust[k]*.14-158)/107))*max(0,min(1,pitch*9))
            pixels.append(tuple(clamp(c+(255-c)*a) for c in sky_color))
    sky.putdata(pixels)
    textures["sky"]=sky
firmament()

def rgb(c,f=1):
    if isinstance(c,str): c=bytes.fromhex(c)
    return tuple(clamp(k*f) for k in c)

def face(v,c,mat="",uv=None):
    if uv is None: uv=[(0,1),(1,1),(1,0),(0,0)]
    colors=c if isinstance(c,list) else [rgb(c)]*len(v)
    for k in range(1,len(v)-1):
        for i in (0,k,k+1):
            meshes[name][mat].append((*v[i],*uv[i],*colors[i],255))

def quad(a,b,c,d,paint,mat="",sx=1,sy=1):
    face([a,b,c,d],paint,mat,[(0,sy),(sx,sy),(sx,0),(0,0)])

def box(x,y,z,w,h,d,c,mat="",tile=2,solid=False):
    if solid: walls.append([x,y,z,w*.5,h*.5,d*.5])
    ring=[(x+u*w*.5,z+v*d*.5) for u,v in [(-1,1),(1,1),(1,-1),(-1,-1)]]
    lo=[(a,y-h*.5,b) for a,b in ring]
    hi=[(a,y+h*.5,b) for a,b in ring]
    for i,br in enumerate([.96,.6,.54,.75]):
        j=(i+1)%4
        quad(lo[i],lo[j],hi[j],hi[i],[rgb(c,br*.82),rgb(c,br*.82),rgb(c,br),rgb(c,br)],mat,max(1,round((w if i%2==0 else d)/tile)),max(1,round(h/tile)))
    quad(*hi,rgb(c,1.08),mat,max(1,round(w/tile)),max(1,round(d/tile)))
    face(lo[::-1],rgb(c,.5),mat)

def drum(x,y,z,r,h,c,n=10,axis=1,top=None):
    if top is None: top=r
    def point(a,t):
        u=(top if t>0 else r)*cos(a)
        v=(top if t>0 else r)*sin(a)
        dx,dy,dz=[(t,u,v),(u,t,v),(u,v,t)][axis]
        return x+dx,y+dy,z+dz
    for i in range(n):
        a,b=i*tau/n,(i+1)*tau/n
        l,m,u,v=point(a,-h/2),point(b,-h/2),point(b,h/2),point(a,h/2)
        quad(l,m,u,v,rgb(c,.77+.18*sin(a)-.09*cos(a)))
        face([[(x+h/2,y,z),(x,y+h/2,z),(x,y,z+h/2)][axis],u,v],rgb(c,1 if axis else .68))
        face([[(x-h/2,y,z),(x,y-h/2,z),(x,y,z-h/2)][axis],l,m],rgb(c,.69))

def shadow(x,z,rx,rz,y=.015):
    quad((x-rx,y,z-rz),(x+rx,y,z-rz),(x+rx,y,z+rz),(x-rx,y,z+rz),"ffffff","shadow")

def dome():
    global name
    name="sky"
    def p(i,j):
        a,b=(i/64-.5)*tau,(.5-j/32)*pi
        return (160*sin(a)*cos(b),160*sin(b),-160*cos(a)*cos(b))
    for j in range(32):
        for i in range(64):
            corners=[(i,j),(i+1,j),(i+1,j+1),(i,j+1)]
            face([p(a,b) for a,b in corners],"ffffff","sky",[(a/64,b/32) for a,b in corners])
    name="ocean"
    def lagoon(x,z):
        depth=min(1,max(0,(-x-1)*.5+max(0,abs(z)-4)*.36))
        return rgb((146-86*depth,255-131*depth,233-62*depth))
    for i in range(-12,12):
        for j in range(-12,12):
            coords=[(i,j),(i+1,j),(i+1,j+1),(i,j+1)]
            face([(x*10,-.58,z*10) for x,z in coords],
                 [lagoon(x,z) for x,z in coords],"sea",[(x*2,z*2) for x,z in coords])
    name="island"
dome()

def rock(x,z,r,h,y=0,green=False):
    n=rng.randrange(6,10)
    angle=rnd(0,2)
    dx,dz=rnd(-.3,.3),rnd(-.3,.3)
    pts=[(cos(angle+a*tau/n)*rnd(.79,1.17),sin(angle+a*tau/n)*rnd(.74,1.19),rnd(.83,1.08)) for a in range(n)]
    def ring(scale,t):
        return [(x+r*(a*scale+dx*t),y+h*b*t,z+r*(c*scale+dz*t)) for a,c,b in pts]
    prev=ring(1.13,-.24)
    tint=rng.choice(["ce855a","eaac79","b78063","e8a775","d78e54","af7963"])
    strata=[(1,.18,.77),(.82,.74,.98),(.6,1,1.14)]
    if h>2:
        strata=[(1.05,.17,.71),(.91,.42,.90),(.89,.46,1.25),(.81,.51,.76),
                (.80,.84,.96),(.75,.875,.84),(.74,.97,1.14),(.65,1,1.26)]
    for scale,t,light in strata:
        cur=ring(scale,t)
        for i in range(n):
            j=(i+1)%n
            a=angle+(i+.5)*tau/n
            sun=sin(a)*.75-cos(a)*.55
            col=rgb(tint,light*(.84+.32*sun))
            cool=max(0,-sun)
            col=rgb((col[0],col[1]+13*cool,col[2]+41*cool))
            low=rgb(col,.80 if t<.51 else .92)
            quad(prev[i],prev[j],cur[j],cur[i],[low,low,col,col],"basalt",max(1,r/3),max(1,h/8))
        prev=cur
    for i in range(n):
        face([prev[i-1],prev[i],(x+dx*r,y+h,z+dz*r)],"bbc689" if green else rgb(tint,1.2),"lichen" if green else "basalt")

# A broad plateau, a cut through the rock and a long sandy drive along the bay.
for i in range(35):
    a=i*2.39
    r=rnd(54,88)
    rock(r*sin(a),r*cos(a),rnd(4,13),rnd(3,14),-1)
for z in range(-41,40,5):
    rock(28+rnd(-2,3),z,rnd(6,10),rnd(9,24),-1,True)
for x in range(-5,25,5):
    rock(x,-44,rnd(5,11),rnd(6,18),-1,True)
    rock(x,39,rnd(5,11),rnd(5,15),-1,True)
for x,z,r,h in [(16,6,5,8),(17,8,4,10),(16,-23,5,13),(13,26,6,7),(-5,-35,7,10),(-17,-18,3,4),(-22,-23,4,7),(-6,29,3,4)]:
    rock(x,z,r,h,-.5,True)
    if x>=0: walls.append([x,3,z,r*.72,3,r*.72])
# The main footpath meanders through the grass. Vary colour per vertex.
def ground(x,z):
    dist=abs(x-1.6*sin(z*.23))
    if z<0 and z>-19 and x>1: dist=0
    f=max(0,min(1,(dist-1.5+rnd(-.95,.95))*.46))*min(1,max(0,(x+6)*.5))
    light=1-.27*max(0,min(1,(x-10)/5))
    if -18<z<-3 and x>0: light*=.69
    return rgb((249-136*f,215-35*f,170-84*f),light*rnd(.89,1.1))
colors={(x,z):ground(x,z) for z in range(-40,37) for x in range(-8,21)}
for z in range(-40,36):
    for x in range(-8,20):
        coords=[(x,z),(x+1,z),(x+1,z+1),(x,z+1)]
        face([(u,0,w) for u,w in coords],[colors[p] for p in coords],"grit",[(u/3,w/3) for u,w in coords])
    edge=-10+.42*sin(z*.73)
    # A thin, uneven line of wash along the waterline.
    q0=-9.16+.244*sin(z*.73)
    q1=-9.16+.244*sin((z+1)*.73)
    quad((q0,-.565,z),(q1,-.565,z+1),(q1-.16-.10*cos(z+1),-.565,z+1),(q0-.16-.10*cos(z),-.565,z),"cff9f9","grit")
    quad((-8,0,z),(-8,0,z+1),(-10+.42*sin((z+1)*.73),-1,z+1),(edge,-1,z),"f6d5aa","grit")
walls.extend([[6,-.65,-2,14,.65,38],[19,4,-2,1,4,38],[5,4,-38,14,4,1],[5,4,34,14,4,1]])
for i in range(116):
    rock(rnd(-10,-8.7),rnd(-40,36),rnd(.24,1.45),rnd(.24,1.24),-.6)
# Shore plants in small groups along the cliffs and sandy edge.
def fan(x,y,z,r,seed):
    rr=Random(seed)
    shadow(x,z,r*.7,r*.55,y+.011)
    for i in range(13):
        a=i*2.40
        k=rr.uniform(.7,1.3)*r
        w=k*.125
        h=k*(.43+.75*i/13)
        vx,vz=cos(a),sin(a)
        tx,tz=-vz*w,vx*w
        bend=(.8-.5*i/13)*k
        base=(x,y,z)
        tip=(x+vx*bend,y+h,z+vz*bend)
        mid=(x+vx*bend*.45,y+h*.54,z+vz*bend*.45)
        for s in [-1,1]:
            edge=(mid[0]+s*tx,mid[1]-.055*k,mid[2]+s*tz)
            face([base,edge,mid],[rgb("243c36"),rgb("386448"),rgb("579c65")])
            face([mid,edge,tip],[rgb("579c65"),rgb("386448"),rgb("b8da67")])

for a,(x,z,k) in enumerate([(-6.9,8,.67),(-7,7,.28),(-6.8,-1,.91),(-7.3,-1.7,.45),
                            (-5.6,-19,.72),(-6.3,-20,.37),(8.2,7,.92),(8.5,6,.55),
                            (1.7,1,.62),(1.4,.4,.32),(-5.4,19,.86),(9,-24,.66),
                            (11,22,.86),(10.5,23,.4),(12,4,.62),(6,12,.54)]):
    fan(x,0,z,k,a)
for i in range(1050):
    x,z=rnd(-7.9,17),rnd(-37,33)
    if -19<z<1 and x>0: continue
    if 0<x<5 and 2<z<8: continue
    if abs(x-1.6*sin(z*.23))<2.55: continue
    if i%5==0:
        r=rnd(.06,.32)
        rock(x,z,r,r*.75)
        if r>.15: shadow(x+.04,z,r*1.35,r*1.23,.009)
    else:
        for j in range(6):
            dx,dz=rnd(-.18,.18),rnd(-.18,.18)
            face([(x+dx-.06,0,z+dz),(x+dx+.06,0,z+dz),(x+dx*2,rnd(.09,.31),z+dz*2)],
                 [rgb("655426"),rgb("726939"),rgb(rng.choice(["eee78b","cfd56a","9ca23b"]))])

white="f4f4ec"
orange="ff741f"
dark="303e4d"
iron="677789"
blue="66fcff"
name="cargo"
box(0,0,0,.94,.94,.94,"b7c5c6","hull")
for side in [-1,1]:
    box(0,.27*side,0,1,.08,1,dark)
    box(0,.46*side,0,.98,.08,.98,iron)
    for k in [-1,1]:
        box(.39*side,0,.39*k,.2,1,.2,"455261")
    box(0,0,side*.475,.57,.3,.03,orange)
    box(0,0,side*.495,.22,.11,.015,dark)
    box(0,0,side*.505,.11,.028,.01,blue)
    box(.475*side,0,0,.03,.26,.56,orange,"stripe")
box(0,.48,0,.69,.05,.42,orange)
name="contact"
shadow(0,0,.78,.62,.01)

# Station 07. The same wall specification builds the visual and the Box3D hulls.
name="station"
def wall(x,z,w,d):
    for y,h,col in [(.42,.84,iron),(1.72,1.76,white),(2.94,.68,orange),(4.34,2.12,white),(5.5,.20,dark)]:
        box(x,y,z,w,h,d,col,"hull")
    walls.append([x,2.8,z,w/2,2.8,d/2])
wall(3.0,-5,4,.65)
wall(13,-5,6,.65)
wall(8.5,-17,15,.65)
wall(15.7,-11,.6,12)
wall(1.3,-6.2,.6,2.4)
wall(1.3,-15.8,.6,2.4)
box(1.3,.51,-11,.6,1.02,7.2,iron,"hull",solid=True)
box(1.3,4.4,-11,.6,2.4,7.2,white,"hull",solid=True)
box(1.3,3.35,-11,.67,.24,7.2,orange)
for z in [-14.6,-11,-7.4]:
    box(1.3,2,z,.62,2.4,.15,dark)
box(7.5,4.75,-5,5,1.7,.65,white,"hull",solid=True)
box(8.5,5.7,-11,15.6,.38,12.7,iron,"hull",solid=True)
box(8.5,.005,-11,14.4,.07,12,"8998a5","hull")
box(7.5,.007,-4.55,5,.066,1.1,iron,"hull")
for x in [5,10]:
    box(x,2,-4.78,.44,4,.9,dark,"hull",solid=True)
    box(x,2,-4.29,.21,4,.11,orange)
    box(x,1,-4.20,.28,.8,.10,orange,"stripe")
    box(x,2.74,-4.19,.1,.79,.07,blue)
    box(x,.049,-10,.095,.01,9.4,orange)
box(7.5,3.96,-4.57,5.5,.6,1.3,dark,solid=True)
box(7.5,4.36,-4.37,5.7,.2,1.8,orange)
box(7.5,3.94,-3.9,1.48,.11,.08,"afffff")
for x in [1.32,4.24,10.8,15.5]:
    box(x,2.65,-4.6,.58,5.5,.87,"b4bfbe","hull")
    box(x,.91,-4.3,.76,1.82,.8,iron,solid=True)
    box(x,2.94,-4.14,.58,.68,.12,orange)
    box(x,4.77,-4.13,.22,.85,.11,dark)
for z in [-6,-10,-14]:
    box(8.5,4.88,z,14,.62,.62,dark,"hull")
    for x in [3.7,8.5,13.3]:
        box(x,4.54,z,2.55,.09,.38,"cbffff")
    for x in [4.3,12.7]:
        box(x,1.8,z,.5,3.8,.77,iron,"hull",solid=True)
        box(x,2,z,.57,.53,.81,orange)
# Power racks on the back wall.
for x in [3,5,10,12,14]:
    box(x,1.7,-16.2,1.8,3.4,.92,dark,"hull",solid=True)
    for y in [.6,1.2,1.8,2.4,3.0]:
        box(x,y,-15.71,1.56,.36,.1,iron)
        box(x-.46,y,-15.64,.32,.067,.05,blue)
# Roof control room and a rotating beacon mast.
box(9.8,6.45,-10,8,1.25,6,white,"hull")
box(9.8,7.07,-10,8.3,.27,6.25,orange)
box(9.8,7.92,-10,8,1.52,6,"16364d","hull")
for x in [5.9,7.8,9.8,11.8,13.7]:
    box(x,7.94,-6.94,.18,1.6,.18,iron)
box(9.8,8.82,-10,8.7,.44,6.65,"d4dad6","hull")
box(9.8,9.11,-10,8.15,.17,6.15,dark)
for x,z,h in [(6.6,-10,3.7),(7.5,-9,2.1),(14,-7,4.2)]:
    drum(x,8.8+h/2,z,.065,h,dark,6)
    drum(x,8.8+h,z,.11,.18,"ff5021")
    box(x,8.6+h*.75,z,1.2,.08,.08,white)
drum(11,9.55,-10,1.23,.84,iron)
for i in range(6):
    a,b=i*pi/12,(i+1)*pi/12
    drum(11,9.9+.85*(sin(a)+sin(b)),-10,1.7*cos(a),1.7*(sin(b)-sin(a)),white,12,1,1.7*cos(b))
for i in range(16):
    box(1+i,6.32,-5.1,.07,.87,.07,dark)
for y in [6.25,6.74]:
    box(8.5,y,-5.1,15.1,.07,.07,dark)
# Contact shading under the canopy and along the inside of the walls.
quad((1,.012,-4.76),(15.9,.012,-4.76),(16.6,.012,-3.48),(1.6,.012,-3.48),"9f8c72","grit",6,1)
for x in [3.7,8.5,13.3]:
    for z in [-6,-10,-14]:
        quad((x-2.4,.046,z-1.6),(x+2.4,.046,z-1.6),(x+2.4,.046,z-1.1),(x-2.4,.046,z-1.1),"718392","hull",3,1)
# A painted industrial stencil.
def label(x,y,z,size):
    for k,row in enumerate(["1110111","1010001","1010010","1010010","1110010"]):
        for j,c in enumerate(row):
            if c=='1': box(x+j*size,y-k*size,z,size*1.005,size*1.005,.044,white)
box(13,2.11,-4.63,3.34,3.04,.16,"304453")
label(11.76,2.9,-4.52,.41)
for i in range(4): box(2.84,1.86+i*.17,-4.6,1.7,.085,.2,dark)
# Landing guides, low retaining blocks and a distant relay tower.
for i in range(6):
    for x in [5.5,9.5]: box(x,.019,-3.2+i*.93,.13,.015,.61,"fff3bc")
for x in [-4.3,4.5]:
    for z in [-22,-28]:
        box(x,.48,z,.32,.96,.32,dark,solid=True)
        box(x,.73,z,.34,.18,.34,orange)
        box(x,1.01,z,.3,.16,.3,blue)
drum(-1,2,-32,2.2,4,iron,8,1,1.2)
drum(-1,4.3,-32,1.7,.6,orange)
drum(-1,8.2,-32,.37,7.6,white,8,1,.13)
drum(-1,10.1,-32,.5,.5,orange)
drum(-1,12,-32,.18,.3,"ff5420")
walls.append([-1,2,-32,1.6,2,1.6])

# Rover. The physics centre is 0.84m above the ground. Local forward is -Z.
name="rover"
box(0,-.29,0,1.63,.37,3.54,dark)
box(0,.01,0,1.83,.43,3.3,orange,"hull")
box(0,.31,-1.2,1.76,.36,.95,orange)
box(0,.33,1.14,1.8,.47,1.06,orange)
box(0,.73,0,1.54,.9,1.54,"193642","hull")
box(0,1.26,0,1.84,.17,1.86,"ff9b37")
box(0,1.39,0,1.54,.12,1.46,white)
box(0,1.5,-.4,1.16,.11,.21,dark)
box(0,1.5,-.513,1.07,.08,.04,blue)
drum(.66,1.98,.49,.024,1.3,dark,5)
drum(.66,2.64,.49,.049,.10,orange)
for i in [-1,1]:
    box(i*.79,.75,0,.105,1,.13,dark)
    box(i*.82,.36,0,.08,.11,1.62,white)
    for j in [-1,1]:
        box(i*.79,.76,j*.79,.14,.95,.14,orange)
        box(i*.69,.089,j*1.67,.31,.16,.09,"ff4020" if j==1 else "defaff")
        box(0,-.25,j*1.77,1.86,.19,.16,iron)
    for z in [-1.25,0,1.25]:
        drum(i*.97,-.38,z,.48,.42,"2c2d34",12,0)
        drum(i*1.19,-.38,z,.305,.06,iron,10,0)
        drum(i*1.23,-.38,z,.196,.05,dark,8,0)
        drum(i*1.26,-.38,z,.10,.045,orange,6,0)
    box(i*.99,.16,0,.42,.15,3.42,"e66921")
    box(i*.33,.514,-1.25,.148,.06,.86,white)
    box(i*.37,.59,1.18,.16,.06,.86,white)
for i in range(5): box(0,-.026+i*.067,1.681,.82,.039,.08,"262d33")
box(0,-.06,-1.68,.74,.18,.07,dark)
box(0,.27,1.701,.87,.125,.11,orange,"stripe")
name="roverShadow"
shadow(.15,.16,1.5,2.22)
# Autonomous survey walkers. Body and legs pivot independently.
name="bot"
teal="2d9294"
box(0,.18,0,1.23,.69,.79,teal,"hull")
box(0,.14,-.38,1.18,.49,.24,"172430")
box(0,.164,-.515,.79,.11,.08,"26ffff")
box(0,.164,-.56,.36,.054,.03,"daffff")
box(0,.53,0,1.02,.16,.62,"56ada5")
box(0,-.248,0,.76,.19,.49,dark)
for i in (-1,1):
    box(.63*i,.08,0,.197,.62,.65,iron)
    box(.646*i,.174,0,.206,.15,.68,orange)
    box(i*.38,.116,.41,.13,.23,.09,blue)
drum(.45,.87,.2,.023,.82,dark,5)
drum(.45,1.28,.2,.043,.09,orange)
name="leg"
box(0,-.19,0,.21,.49,.21,iron)
drum(0,-.415,0,.16,.31,dark,8,0)
box(0,-.61,0,.31,.34,.31,teal)
box(0,-.81,-.078,.34,.16,.51,dark)
box(0,-.709,-.12,.33,.06,.31,orange)
# Three signal pylons. Orange before activation, cyan when online.
for i in [0,1]:
    name=["offline","online"][i]
    col=[orange,blue][i]
    drum(0,-.76,0,.62,.26,iron,8,1,.47)
    drum(0,-.1,0,.29,1.14,dark,8)
    for h in [-.42,-.19,.04]: drum(0,h,0,.31,.075,col,8)
    drum(0,.56,0,.43,.28,white,8)
    drum(0,.98,0,.23,.56,col,6)
    drum(0,1.32,0,.29,.12,dark,6)
    for j in [-1,1]: box(j*.37,1,0,.09,.79,.24,iron)
name="spark"
drum(0,0,0,.056,.16,blue,6)
name="scanner"
box(0,-.04,.02,.22,.21,.43,"404651")
box(0,.035,.01,.228,.151,.41,white,"hull")
box(0,.052,-.15,.236,.153,.092,orange)
box(0,.074,.152,.246,.174,.159,orange)
box(0,.165,.184,.128,.021,.055,dark)
for x in [-.092,.092]:
    box(x,.157,.186,.035,.022,.097,iron)
box(0,.08,.24,.191,.129,.054,dark)
box(0,.08,.269,.153,.076,.013,"183d48")
for i in range(4): box(-.05+.034*i,.08,.278,.021,.041,.013,blue)
box(-.12,.021,0,.019,.035,.14,iron)
for i in range(3): box(0,.117,-.049+i*.038,.168,.026,.016,iron)
box(0,.109,.002,.112,.021,.18,dark)
box(0,.123,.002,.046,.01,.125,blue)
box(0,-.14,.209,.179,.182,.123,"2a3241")
box(0,-.225,.249,.217,.132,.148,white)
box(0,-.307,.275,.223,.142,.159,orange)

from export import export
export(root,meshes,textures,walls)

def tone(filename,freq,duration):
    with wave.open(str(root/filename),'wb') as out:
        out.setparams((1,2,22050,0,'NONE',''))
        samples=bytearray()
        for i in range(round(22050*duration)):
            t=i/22050
            a=t/duration
            signal=sin(tau*freq*t*(1+.45*a))+.2*sin(tau*freq*t*2)
            samples.extend(struct.pack('<h',int(4600*signal*(1-a)**2*min(1,a*60))))
        out.writeframes(samples)
tone('scan.wav',245,.19)
tone('link.wav',660,.46)
icon=Image.new("RGBA",(1024,1024))
d=ImageDraw.Draw(icon)
d.rounded_rectangle((53,53,971,971),radius=206,fill="#102537")
d.ellipse((185,185,839,839),fill="#ff812b")
d.polygon([(512,256),(190,806),(834,806)],fill="#102537")
d.line((122,684,902,340),fill="#8cf8ff",width=58)
icon.save(root/'Aurelia.icns')
icon.resize((64,64),Image.Resampling.LANCZOS).save(root/'icon.png')
