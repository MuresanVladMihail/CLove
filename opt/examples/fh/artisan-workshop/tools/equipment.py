"""Sculta construction and material bake of removable trays, sanding block and brush."""
from model import dims,U
from finish import wood,attribute,transform,indices,export,read_glb
from PIL import Image,ImageDraw
from collections import defaultdict
from pathlib import Path
import numpy as np
import sys
from sculta_asset import evaluate

lines=[]
colours={'pear':'#AD6735','felt':'#2D5042','brass':'#E9B76A','sand':'#AB6538','hairs':'#DAB17D','ebony':'#412324'}
def add(name,shape,mat,at):
    rgb=','.join(f'{x/255:.4f}' for x in bytes.fromhex(colours[mat][1:]))
    lines.append(f'{name}__{len(lines)} = {shape} | move({dims(at[0],-at[1],at[2])}) | mat("{mat}",color=({rgb}))')
def block(name,w,h,t,r,mat,x=0,z=0,top=0):
    b=f'box({dims(w,h,t)})'
    if r: b+=f' | bevel(all,{r*U:.7f})'
    add(name,b,mat,(x,z,top-t/2))
def tray(name,w,h,rows):
    cell=(h-14)/rows
    body=f'box({dims(w,h,26)}) | bevel(all,0.0024)'
    cuts=[]
    for j in range(rows):
        z=-h/2+7+(j+.5)*cell
        hole=f'box({dims(w-28,cell-14,24)}) | bevel(vertical,0.0048) | move({dims(0,-z,9)})'
        body+=f' | cut({hole})'
        cuts.append(z)
    add(name,body,'pear',(0,0,-13))
    for z in cuts:
        block(name,w-29,cell-15,4,1.2,'felt',z=z,top=-12)
    for sign in (-1,1):
        block(name,w-14,1.3,1,0,'brass',z=sign*(h/2-7),top=.4)
        block(name,1.3,h-14,1,0,'brass',x=sign*(w/2-7),top=.4)
        for side in (-1,1):
            add(name,f'cyl({dims(2.6,1.2)},segs=12)','brass',(sign*(w/2-7),side*(h/2-7),.4))
def tools():
    for name,w,h,n in [('rack',410,388,3),('sorting',410,446,3),('sanding',525,446,3),('loose',525,485,1)]:
        tray(name,w,h,n)
    block('pad',112,70,7,2,'sand',top=-12)
    block('pad',116,72,16,5,'pear',top=2)
    block('pad',98,53,6,2.4,'ebony',top=6)
    for x in [-40,40]:
        block('pad',2,45,2,.4,'brass',x=x,top=6.6)
    for i in range(-5,6):
        block('pad',2.4,34,2,0.7,'pear',x=i*6,top=7)
    # Brush points toward -Z, pivot at tips. A slightly uneven fan of bristles.
    for i in range(-18,19):
        length=47+(i*37)%5-abs(i)*.27
        block('brush',3.1,length,8,.8,'hairs',x=i*3,z=54-length*.5,top=0)
    block('brush',118,38,12,2,'brass',z=68,top=3)
    for z in (53,58,80):
        block('brush',112,1.5,2,.6,'ebony',z=z,top=3.6)
    block('brush',112,27,10,3,'pear',z=99,top=1)
    block('brush',34,132,14,6,'ebony',z=172,top=3)
    for z in (121,126,217):
        block('brush',31,2,2,.6,'brass',z=z,top=4)
def bake():
    doc,data=read_glb(Path('art/tools.glb'))
    meshes=defaultdict(lambda:defaultdict(list))
    for n in doc['nodes']:
        group=n['name'].split('__')[0]
        for part in doc['meshes'][n['mesh']]['primitives']:
            tag=doc['materials'][part['material']]['name']
            xyz=np.array([transform(p,n) for p in attribute(doc,data,part['attributes']['POSITION'],3)])/U
            for face in xyz[np.array(indices(doc,data,part,len(xyz))).reshape(-1,3)]:
                normal=np.cross(face[1]-face[0],face[2]-face[0])
                normal/=np.linalg.norm(normal)
                light=max(0,normal@[-.61,.71,-.37])
                fade=min(255,int(255*(.39+light*.85)))
                for x,y,z in face:
                    u,v=x/530+.5,z/530+.5
                    if tag=='hairs': u,v=z/75,x/90
                    if tag=='felt': u,v=x/173,z/153
                    meshes[group][tag].append((x*U,y*U,z*U,u,v,fade,fade,fade,255))
    textures={k:wood(800,800,list(bytes.fromhex(c[1:]))) for k,c in colours.items()}
    for key in ['felt','sand']:
        rng=np.random.default_rng(92)
        tone=list(bytes.fromhex(colours[key][1:]))
        textures[key]=Image.fromarray(np.uint8(rng.normal(0,8,(256,256,1))+tone))
    export(Path('game/models'),meshes,textures,filename='tools.glb')
if __name__=='__main__':
    tools()
    source=Path('art/tools.sculta')
    source.write_text('\n'.join(lines)+'\n')
    evaluate(sys.argv[1],'tools')
    bake()
