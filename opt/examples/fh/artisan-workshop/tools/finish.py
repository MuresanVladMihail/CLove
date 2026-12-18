"""Planar veneer grain, engraved brass lines and directional light for the Sculta export."""
from model import *
from PIL import Image,ImageDraw,ImageFilter
import numpy as np
from collections import defaultdict
import math
sys.path.insert(0,str(Path(__file__).resolve().parents[5]/'art/sculta'))
from bake import read_glb,attribute,transform,indices,export
out=Path('game/art')
rng=np.random.default_rng(42)
def wood(w,h,base):
    y,x=np.mgrid[0:h,0:w].astype('f')
    def noise(a,b):
        return np.array(Image.fromarray(rng.standard_normal((b,a)).astype('f')).resize((w,h),3))
    t=y+noise(4,4)*h*.021+noise(9,8)*h*.003+np.sin(x/w*12+y/h*7)*h*.008
    r=noise(6,h//9)*7+noise(18,h//2)*7+noise(w,h)*4
    q=np.take_along_axis(r,t.astype(int)%h,axis=0)
    k=(np.sin(t*.19+2*np.sin(t*.039)+noise(5,12))*.5+.5)
    v=1+(q+7*(.5-k)-16*k**8+noise(4,6)*6)/100-.115*(x/w+y/h-1)
    return Image.fromarray(np.clip(v[:,:,None]*base,0,255).astype('uint8'))
def lidart(base,slots):
    n=1584
    im=wood(n,n,levels[base]['wood'])
    d=ImageDraw.Draw(im)
    def p(x,y):return round((264+x)*3),round((264+y)*3)
    gold='#ecc586'
    dark='#331d13'
    def line(pts,w=1,c=gold):
        d.line([p(x,y) for x,y in pts],c,max(1,round(w*3)),joint='curve')
    def ring(x,y,r,w=1,c=gold,fill=None):
        d.ellipse([p(x-r,y-r),p(x+r,y+r)],fill,c,round(w*3))
    def border(a,w,c):
        d.rectangle([p(-a,-a),p(a,a)],outline=c,width=round(w*3))
    for a,w,c in [(259,3,dark),(256,1,'#ffdea2'),(251,10,'#482219'),(250,1,gold),(242,1,gold),(235,2,dark),(233,1,gold),(228,.7,gold)]:
        border(a,w,c)
    for i in range(-243,244,9):
        for j in [-1,1]:
            line([(i,j*249),(i+6,j*244)],1,'#ad733e')
            line([(j*249,i),(j*244,i+6)],1,'#ad733e')
    if levels[base]['engraving']!='rosette':
        from engraving import engrave
        if levels[base]['engraving']!='plain': engrave(levels[base]['engraving'],line,ring)
    else:
        for radius,w,c in [(216,4,dark),(215,1.3,gold),(210,.7,gold),(29,2,gold),(25,1,'#c28745')]:
            ring(0,0,radius,w,c)
        for i in range(96):
            a=i*pi/48
            ring(204*cos(a),204*sin(a),1 if i%4 else 2,.8,gold,gold)
    for s in slots:
        a=place(s)
        line(a+[a[0]],5,dark)
        line(a+[a[0]],2.6,'#f1cd8a')
    if levels[base]["engraving"]!="rosette": return im
    def polar(a,r,t=0):
        return (r*sin(a)+t*cos(a),-r*cos(a)+t*sin(a))
    def star(a,r,h,w):
        pts=[polar(a,r+h,0),polar(a,r,w),polar(a,r-h,0),polar(a,r,-w)]
        d.polygon([p(*pt) for pt in pts],fill='#f4d197')
        d.polygon([p(*pt) for pt in [pts[0],pts[1],pts[2]]],fill='#bd7a3a')
    for i in range(8):
        a=i*pi/4
        star(a,13,10,3.8)
        b=a+pi/8
        star(b,173,22,6)
        for t in [-1,1]:
            line([polar(b,137+58*j/40,t*21*sin(j*pi/40)) for j in range(41)],1.2)
            line([polar(b,128+62*j/40,t*30*sin(j*pi/40)) for j in range(41)],.65)
            for r in [150,159,168,177]:
                ring(*polar(b,r,t*(r-131)*.28),1,1,gold,gold)
        if i%2:
            star(a,194,10,4)
            for t in [-1,1]:
                for j in range(2):
                    line([polar(a,216+54*k/40+j*10*sin(k*pi/40),t*(65-48*k/40+8*sin(k*pi/40))) for k in range(41)],1)
                ring(*polar(a,219,t*78),4,1)
                ring(*polar(a,219,t*78),1,1,gold,gold)
            star(a,302,10,5)
    ring(0,0,6,1,gold,'#e6ac54')
    return im

def veneers():
    for k,path in enumerate(profiles):
        mask=Image.new('L',(400,400))
        d=ImageDraw.Draw(mask)
        pts=[(200+2*x,200+2*y) for x,y in path]
        d.polygon(pts,255)
        grain=wood(600,600,[218,214,208])
        im=grain.rotate(61,resample=2).crop((100,100,500,500))
        right=grain.rotate(-61,resample=2).crop((300,100,500,500)).point(lambda c:c*.81)
        im.paste(right,(200,0))
        d=ImageDraw.Draw(im,'RGBA')
        d.line(pts+[pts[0]],(67,37,20,180),4)
        d.line([(200,30),(200,370)],(255,244,200,125),2)
        im.putalpha(mask)
        im.save(out/f'face{k}.png')
        d=ImageDraw.Draw(mask)
        d.line(pts+[pts[0]],255,11)
        d.polygon(pts,0)
        a=Image.new('RGBA',mask.size,(255,255,255))
        a.putalpha(mask.filter(ImageFilter.GaussianBlur(1)))
        a.save(out/f'ring{k}.png')
def bake(base,design):
    doc,data=read_glb(Path(f'art/{base}.glb'))
    meshes=defaultdict(lambda:defaultdict(list))
    for node in doc['nodes']:
        name=node['name']
        group=name if name in names else 'box'
        for part in doc['meshes'][node['mesh']]['primitives']:
            mat=doc['materials'][part['material']]['name']
            xyz=np.array([transform(p,node) for p in attribute(doc,data,part['attributes']['POSITION'],3)])/U
            print(name,np.round(np.min(xyz,0),3),np.round(np.max(xyz,0),3))
            if group!='box':
                assert abs(xyz[:,1].max())<.01 and abs(xyz[:,1].min()+5)<.01
            for face in xyz[np.array(indices(doc,data,part,len(xyz))).reshape(-1,3)]:
                normal=np.cross(face[1]-face[0],face[2]-face[0])
                normal/=np.linalg.norm(normal)
                light=max(0,normal@[-.61,.71,-.37])
                fade=min(255,int(255*(.28+light)))
                if name=='lid' and face[:,1].mean() < -1:
                    fade=97 if normal[1]>.99 else min(fade,107)
                for x,y,z in face:
                    u,v=x/532+.5,z/532+.5
                    if mat=='walnut': u,v=x/528+.5,z/528+.5
                    if mat=='gold':u,v=x/25,z/15
                    meshes[group][mat].append((x*U,y*U,z*U,u,v,fade,fade,fade,255))
    export(Path('game/models'),meshes,{'walnut':lidart(base,design),'maple':wood(512,512,[206,148,91]),'gold':wood(96,96,[241,182,91])},filename=base+'.glb')
if __name__=='__main__':
    veneers()
    for base,design in drawings.items():
        # A new level or different ordering must not change another lid's grain.
        rng=np.random.default_rng(list(base.encode()))
        bake(base,design)
