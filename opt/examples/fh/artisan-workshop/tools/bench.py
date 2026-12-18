"""Sculta construction of the joiner's bench. Drawing units are measured on the desk."""
from math import sin, cos, radians, pi
from random import Random
import sys
from sculta_asset import evaluate
from xml.etree import ElementTree as ET
from pathlib import Path

U=.402/640
TOP=-.018
rng=Random(72)
raw=[]
colours={
    'oak':'9c4c22','frame':'613419','metal':'d1c5b6','brass':'d99c44','bronze':'744320',
    'copper':'af6531','ebony':'47200f','bone':'edd292','linen':'657352','rim':'fff0cd',
    'china':'e7debd','cobalt':'154b68','brew':'be5806','twig':'83622e','olive':'738038',
    'leaf':'627142','bark':'7c4728','maple':'e5b478','cherry':'b3582f','rose':'8a4023',
    'pencil':'192c33','lead':'1c1513','brighter':'99a44e','oil':'fff8db',
}
def fmt(*args):return ','.join(f'{a:.8f}' for a in args)
def size(*args):return fmt(*(x*U for x in args))
def pos(x,y,h):return fmt((x-640)*U,(400-y)*U,TOP+h*U)
def add(name,shape,mat,x=640,y=400,h=0,rot=None):
    if rot:shape+=f' | rot({fmt(*rot)})'
    rgb=fmt(*(v/255 for v in bytes.fromhex(colours[mat])))
    raw.append(f'{name}__{len(raw)} = {shape} | move({pos(x,y,h)}) | mat("{mat}",color=({rgb}))')
def board(name,mat,x,y,h,w,d,t,bevel=0,angle=0):
    shape=f'box({size(w,d,t)})'
    if bevel:shape+=f' | bevel(all,{bevel*U:.8f})'
    add(name,shape,mat,x,y,h,rot=(0,0,-angle))
def lathe(name,mat,x,y,h,points,rot=None,n=24):
    coords=','.join('('+size(r,z)+')' for r,z in points)
    add(name,f'revolve([{coords}],segs={n})',mat,x,y,h,rot)
def rod(name,mat,x,y,h,r,l,rot=None,n=24):
    add(name,f'cyl({size(r,l)},segs={n})',mat,x,y,h,rot)
def cord(name,mat,points,r):
    coords=','.join('('+pos(*p)+')' for p in points)
    add(name,f'tube([{coords}],r={r*U:.8f})',mat)
def slab(name,mat,x,y,h,points,t,rot=None):
    coords=','.join('('+size(a,b)+')' for a,b in points)
    add(name,f'extrude2d([{coords}],z0={-t*U/2:.8f},z1={t*U/2:.8f})',mat,x,y,h,rot)
def oval(name,mat,x,y,h,rx,ry,rz,rot=None):
    add(name,f'sphere({U:.8f},segs=16) | scale({fmt(rx,ry,rz)})',mat,x,y,h,rot)

def planks():
    # Keep narrow chamfers and recessed joints across the full width.
    ends=[-910,-570,-236,69,355,661,980,1310,1710]
    for i,(a,b) in enumerate(zip(ends,ends[1:])):
        board('plank'+str(i),'oak',640,(a+b)/2,-37,3860,b-a-.55,74,.65)
    for x in (-720,2000):
        board('trestle','frame',x,400,-160,224,2400,172,3)
        for y in (-655,1455):
            board('leg','frame',x,y,-701,212,212,1180,5)
    for y in (-764,1564):board('skirt','frame',640,y,-174,2690,178,192,3)
    # Flush, slotted bronze fixing screws beyond the standard field of view.
    for y in (90,335,378,640):
        for x in (-96,1374):
            rod('fastener','bronze',x,y,.25,9,1)
            rod('head','brass',x,y,.85,7,1)
            board('thread','frame',x,y,1.5,12,1.6,.6,angle=rng.randrange(170))

def divider():
    # Left hinge and twin pointed legs.
    x,y=28,195
    for i,angle in enumerate([4,14]):
        a=radians(angle)
        outline=[(-9,0),(-8,-94),(-4,-214),(-2,-236),(2,-236),(5,-205),(8,-112),(9,0)]
        slab('legBrass','brass',x,y,7+2*i,outline,9,(0,0,angle))
        slab('needle','metal',x+224*sin(a),y+224*cos(a),7+2*i,[(-3,0),(0,-104),(3,0)],6,(0,0,angle))
        cord('groove','bronze',[(x+v*sin(a),y+v*cos(a),11.7+2*i) for v in (33,180)],.75)
    for h,r,t,m in [(5,27,9,'bronze'),(13,25,11,'brass'),(20,19,4,'bronze'),(23,17,5,'brass'),(26,9,5,'metal')]:
        rod('pivot',m,x,y,h,r,t,n=48)
    board('drive','ebony',x,y,29,14,2,1,angle=25)
    rod('worm','bronze',44,282,10,3.8,107,(0,90,9))
    for j in range(13):
        rod('thread','brass',57+2.7*j,280-.43*j,10,4.2,1.4,(0,90,9),12)
    rod('lock','brass',86,275,11,15,12,(0,90,9))
    for i in range(3):rod('etch','bronze',82+i*4,275.6-.61*i,11,15.2,.9,(0,90,9))
def chisel():
    # Turned rosewood handle with a rounded heel and inset brass binding.
    def at(v):
        return 1220-v*.012,478+v*.998
    rot=(90,0,-0.69)
    lathe('handle','ebony',*at(0),25,[(16,0),(18,9),(14,24),(12,42),(14,69),(21,125),(25,184),(24,206),(20,217),(15,222),(3,225)],rot,40)
    for h,r,w,m in [(0,18,42,'brass'),(-18,18.3,1.7,'bronze'),(-12,18.3,1,'bronze'),(17,18.5,1.8,'bone'),(28,14.4,1.5,'brass'),(195,25,4,'brass'),(201,25,1,'brass'),(206,24.6,2,'brass')]:
        rod('ferrule',m,*at(h),25,r,w,rot,40)
    lathe('shaft','metal',*at(-22),25,[(9,-36),(7,-17),(11,-8),(12,0)],rot)
    slab('blade','metal',*at(-49),25,[(-8,0),(8,0),(13,28),(14,159),(-14,159),(-13,28)],10,(0,0,-.69))
    board('edge','rim',*at(-202),30.1,28,12,.55,.18,.69)
    for v in (-1,1):
        xt,yt=at(-124)
        board('ridge','brass',xt+v*11,yt,30.2,.8,117,.5,angle=.69)
def tea():
    x,y=65,50
    # Hollow, flared ceramic bowl, concentric glaze accents and a brass lip.
    lathe('cup','china',x,y,0,[(47,0),(52,2),(54,7),(66,12),(78,23),(87,43),(91,61),(90,63),(84,64),(82,60),(79,41),(70,26),(60,16),(40,11),(2,10)],n=64)
    for h,r,w,m in [(56,90,1,'cobalt'),(62,88,1.75,'rim'),(21,77,1,'cobalt')]:
        add('glaze',f'torus({size(r,w)},segs=64)',m,x,y,h)
    rod('tea','brew',x,y,35,77,2,n=64)
    for i in range(9):
        a=rng.uniform(.25,1.1)
        oval('bubble','oil',x+74*cos(a),y+74*sin(a),36,rng.uniform(.4,1.9),1,.8)
def stem(x,y,x1,y1,h):
    cord('stem','twig',[(x,y,h),(x+(x1-x)*.47,y+(y1-y)*.57,h+3),(x1,y1,h+1)],1.8)
def leaf(x,y,x1,y1,h,w,mat):
    from math import atan2,hypot,degrees
    l=hypot(x1-x,y1-y)
    a=degrees(atan2(y-y1,x1-x))
    # Curved almond silhouette folded around the midrib.
    for s in (-1,1):
        pts=[(l*i/12,s*w*sin(i*pi/12)) for i in range(13)]
        slab('leaf',mat if s==1 else 'olive',x,y,h,pts,1,(-s*19,0,a))
    cord('rib','brighter',[(x,y,h+.5),(x1,y1,h+.5)],.55)
def sprigs():
    stem(346,-26,110,41,9)
    for x,y,a,b,h,w in [(222,13,314,26,13,12),(200,21,257,73,17,10),(154,40,171,174,14,12),(145,42,75,151,19,11),(189,29,222,-39,20,11),(230,11,324,9,15,11)]:
        leaf(x,y,a,b,h,w,'leaf')
    stem(144,39,189,76,15)
    for x,y,a in [(170,87,-14),(194,70,40)]:
        oval('fruit','olive',x,y,15,14,20,14,(0,0,a))
        oval('dimple','twig',x+2,y-2,28,1.5,1.6,1)
    stem(1280,-12,1186,77,18)
    leaf(1217,53,1134,18,26,13,'leaf')
    leaf(1197,71,1123,101,29,9,'leaf')
    leaf(1224,52,1249,127,23,11,'leaf')
def samples():
    for i,(x,y,a,m) in enumerate([(1263,-42,27,'rose'),(1278,-50,33,'cherry'),(1299,-74,36,'maple')]):
        board('veneer',m,x,y,2.5+5*i,326,306,4.8,.7,a)
    # Woven mat softened by rounded edges and raised double hem.
    board('linen','linen',-47,868,8,428,398,16,6.6,-31)
    board('linenLayer','linen',-42,854,21,389,378,13,5.5,-31)
    for j in (0,1):
        x,y=4,630+6*j
        cord('seam','bone',[(x,y,28.2),(199,y+323,28.2)],.68)
def shave(x,y,h,a,scale):
    p=[]
    for i in range(49):
        t=i*pi/36
        r=(28-14*t/4)*scale
        p.append((r*cos(t),r*sin(t)))
    q=[(x*.865,y*.865) for x,y in reversed(p)]
    slab('curl','maple',x,y,h,p+q,15*scale,(26,-12,a))
def curls():
    shave(49,560,16,124,.93)
    shave(105,581,9,67,.53)
    shave(1176,389,12,49,.81)
    shave(1178,442,8,-49,.49)
    for i in range(29):
        x=rng.choice([rng.uniform(14,101),rng.uniform(1189,1272)])
        y=rng.choice([rng.uniform(520,589),rng.uniform(217,356)])
        board('chip','maple',x,y,.5,rng.uniform(1,7),rng.uniform(.8,2),1,angle=rng.uniform(0,180))
def build():
    planks();divider();chisel();tea();samples();sprigs();curls()
    source=Path('art/bench.sculta')
    source.write_text('\n'.join(raw)+'\n')
    print(len(raw),'Sculta objects',flush=True)
    evaluate(sys.argv[1],'bench')
    log=Path("art/bench.log").read_text()
    if log.count("WT=ok NM=0 B=0")!=len(raw):
        raise ValueError("Sculta did not certify all solids")
    if len(ET.parse("art/bench.svg").getroot().findall(".//{*}line"))<1000:
        raise ValueError("Missing engineering drawing")
if __name__=='__main__':build()
