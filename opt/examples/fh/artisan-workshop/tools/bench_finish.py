"""Bake the Sculta joiner's bench for CLove. All textures are procedural."""
import numpy as np
from pathlib import Path
from collections import defaultdict
from PIL import Image,ImageDraw,ImageFilter
import sys
import bench_material as material
from bench import U,TOP,colours
sys.path.insert(0,str(Path(__file__).resolve().parents[5]/'art/sculta'))
from bake import read_glb,attribute,transform,indices,export

R=np.random.default_rng(451)
# Atlas coordinates on the horizontal desk. Keep repeats beyond landscape views.
W,H=2816,1792
S=1.38
def raster(x,y):return (x-640)*S+W/2,(y-400)*S+H/2
def noise(w,h,X,Y):
    v=R.standard_normal((Y,X)).astype('f')
    return np.array(Image.fromarray(v).resize((w,h),3))
def rgb(arr):
    return Image.fromarray(np.uint8(np.clip(arr,0,255)))
def soft(im,r):
    return np.asarray(im.filter(ImageFilter.GaussianBlur(r)),dtype='f')/255
def plaster(w,h):
    n=noise(w,h,w,h)*13+noise(w,h,w//3,h//3)*9+noise(w,h,w//9,h//9)*7
    return rgb(227+n)
def wood(w,h,base):
    y,x=np.ogrid[0:h,0:w]
    x=x.astype('f');y=y.astype('f')
    t=y+noise(w,h,6,9)*12+noise(w,h,19,21)*3+noise(w,h,54,67)*.79+noise(w,h,212,190)*.17
    # Grain bending round the eyes of knots and tiny flecks.
    for i in range(10):
        xx=R.uniform(0,w);yy=R.uniform(0,h);rad=R.uniform(6,30)
        t+=19*np.exp(-(((x-xx)/(rad*4))**2+((y-yy)/rad)**2))
    t=t.astype('f')
    g=np.sin(t*.262+np.sin(t*.048)*2.0+noise(w,h,9,23))
    g=np.maximum(g,0)**5*-.07+g*.022
    for M,D,amp in [(11,1,.041),(38,2,.079),(96,1,.056),(148,2,.038),(13,29,.042)]:
        n=noise(w,h,M,h//D)
        g+=np.take_along_axis(n,t.astype('i')%h,axis=0)*amp
    grain=noise(w,h,w,h)
    g+=grain*.047+noise(w,h,w//5,h//3)*.035+noise(w,h,11,8)*.04
    pores=noise(w,h,w//7,h)
    g-=np.maximum(0,pores-1.6)*.22
    im=rgb((1+g[:,:,None])*base)
    return im

def occlusion(scene,stretch,blur):
    mask=Image.new('L',(W,H))
    d=ImageDraw.Draw(mask)
    for name,mat,faces in scene:
        if mat in ('oak','frame'):continue
        x,y,z=faces.reshape(-1,3).T
        a,b=raster(640+(x+(y-TOP)*stretch)/U,400+(z+(y-TOP)*stretch*1.25)/U)
        coords=np.array([a,b]).T.round().astype('i').reshape(-1,6).tolist()
        for tr in coords: d.polygon(tr,255)
    return soft(mask,blur*S)
def desk(scene):
    im=wood(W,H,[144,72,32])
    d=ImageDraw.Draw(im,'RGBA')
    # Fine cuts and scratches in the varnish.
    for i in range(2800):
        x=R.uniform(0,W);y=R.uniform(0,H)
        length=R.exponential(15)
        a=R.normal(0,.27) if i<1940 else R.uniform(0,np.pi)
        dx=length*np.cos(a);dy=length*np.sin(a)
        d.line([(x,y),(x+dx,y+dy)],(61,22,6,60))
        d.line([(x,y+1),(x+dx,y+dy+1)],(248,195,119,46))
    sun=Image.new('L',(W,H))
    d=ImageDraw.Draw(sun)
    # Oblique window mullions softened over the whole scene.
    d.polygon([raster(-640,-720),raster(146,-720),raster(1510,1300),raster(724,1300)],76)
    d.polygon([raster(183,-720),raster(690,-720),raster(2054,1300),raster(1547,1300)],50)
    # The window overlooks a climbing rose. Alternating leaves dapple warm light.
    for cx,cy in [(279,7),(157,40),(513,-79),(174,89),(1060,730),(1115,666),(1087,833),(1177,780)]:
        for i in range(24):
            x=R.normal(cx,76);y=R.normal(cy,48)
            angle=R.normal(.72,.72);a=R.uniform(15,77);b=R.uniform(5,20)
            co=np.cos(angle);si=np.sin(angle)
            t=np.linspace(0,2*np.pi,20)
            d.polygon([raster(x+u*co-v*si,y+v*co+u*si) for u,v in zip(a*np.cos(t),b*np.sin(t))],int(R.uniform(119,242)))
    shade=soft(sun,7*S)*.7+soft(sun,16*S)*.3
    # Leaf silhouettes fall across spots of direct sun.
    leaves=Image.new('L',(W,H))
    d=ImageDraw.Draw(leaves)
    for cx,cy in [(318,51),(245,47),(1128,663),(1023,716)]:
        for i in range(18):
            x=R.normal(cx,100);y=R.normal(cy,74)
            a=R.normal(.83,.39);co=np.cos(a);si=np.sin(a)
            length=R.uniform(24,62);width=R.uniform(6,23)
            t=np.linspace(0,2*np.pi,20)
            d.polygon([raster(x+u*co-v*si,y+v*co+u*si) for u,v in zip(length*np.cos(t),width*np.sin(t))],int(R.uniform(88,230)))
    shadow=soft(leaves,8*S)

    y,x=np.ogrid[:H,:W]
    x=(x.astype('f')-W/2)/S;y=(y.astype('f')-H/2)/S
    vig=np.exp(-((x/960)**2+(y/708)**2))
    glow=np.exp(-(((x+354)/275)**2+((y+227)/308)**2))
    spots=np.exp(-(((x-299)/247)**2+((y-290)/105)**2))
    light=.42+.41*vig+.49*glow+.26*spots+1.23*shade
    light*=1-.56*shadow
    for axis in (69,355,661): light*=1-.18*np.exp(-((y-axis+400)/3)**2)
    light*=1-.44*occlusion(scene,.38,4)
    light*=1-.32*occlusion(scene,.87,10)
    light*=1-.25*occlusion(scene,.06,2)
    light*=1-.23*occlusion(scene,.92,25)
    col=np.array(im,dtype='f')*light[:,:,None]
    col[:,:,1]+=np.maximum(0,light-1)*30
    col[:,:,2]+=np.maximum(0,light-1)*14
    return rgb(col+[3,1,1])
def textiles():
    y,x=np.ogrid[:256,:256]
    a=np.sin(x*.785+y*.785)
    b=np.sin(y*1.57-x*1.57)
    v=1+.088*a+.16*b+noise(256,256,256,256)*.092
    t=np.sin((x+y*.6)*np.pi/64)
    v*=.84+.25*t+.15*np.sin(1.7*t)
    return rgb(v[:,:,None]*[124,118,83])
def brew():
    y,x=np.ogrid[-150:150,-150:150]
    r=(x*x+y*y)**.5/149
    c=np.exp(-(((x-36)/86)**2+((y-57)/68)**2))
    g=.76+c*.69-.66*r**4+noise(300,300,300,300)*.032
    spec=np.exp(-(((x+114)/5)**2+((y-35)/37)**2))*140
    return rgb(g[:,:,None]*[153,79,11]+spec[:,:,None])
def read_scene():
    doc,data=read_glb(Path('art/bench.glb'))
    scene=[]
    for node in doc['nodes']:
        name=node['name'].split('__')[0]
        assert node['extras']['sculta']['watertight']
        for part in doc['meshes'][node['mesh']]['primitives']:
            mat=doc['materials'][part['material']]['name']
            xyz=np.array([transform(p,node) for p in attribute(doc,data,part['attributes']['POSITION'],3)])
            if name.startswith('plank'):
                assert abs(xyz[:,1].max()-TOP)<1e-6
            points=xyz[np.array(indices(doc,data,part,len(xyz))).reshape(-1,3)]
            scene.append((name,mat,points))
    return scene
def vertex_data(name,mat,faces):
    v=faces.reshape(-1,3)
    norm=np.cross(faces[:,1]-faces[:,0],faces[:,2]-faces[:,0])
    norm/=np.linalg.norm(norm,axis=1)[:,None]
    norm=norm.repeat(3,axis=0)
    x=640+v[:,0]/U
    y=400+v[:,2]/U
    z=(v[:,1]-TOP)/U
    texture='patina'
    st=(x/192,y/192)
    base=np.array(list(bytes.fromhex(colours[mat])))
    c=np.full(v.shape,base,dtype='f')
    if mat=='oak':
        texture='oak'
        a,b=raster(x,y)
        st=(a/W,b/H)
        c[:]=255
    if mat in ('ebony','cherry','maple','rose','frame'):
        texture=mat
        if name=='handle':
            st=(.5+(x-1220+(y-478)*.012)/56,(y-470)/280)
            texture='handle'
        else:st=((.87*x+.5*y)/270,(-.5*x+.87*y)/220)
        c[:]=255
    if mat=='brew':
        texture='tea'
        st=(.5+(x-65)/156,.5+(y-50)/156)
        c[:]=255
    if name=='cup':
        texture='ceramic'
        a=np.arctan2(y-50,x-65).reshape(-1,3)
        a=np.unwrap(a,axis=1).reshape(-1)
        st=(a/(2*np.pi),np.clip((65-z)/54,0.01,.99))
        c[:]=255
    if name=='blade':
        texture='blade'
        st=(.5+(x-1220+(y-478)*.012)/32,(y-260)/230)
        c[:]=255
    if mat=='linen':
        texture='linen'
        st=(x/325,y/310)
        c[:]=255
    light=np.maximum(0,norm@[-.63,.69,-.38])
    shade=.34+.78*light+.135*np.maximum(0,norm[:,1])
    if mat=='oak':
        shade=np.minimum(1,shade)
        shade*= [.96,.98,.92,.99,1,.95,.94,1][int(name[-1])]
    if mat=='brew':shade[:]=1
    if mat=='linen':
        shade*=.79+.16*np.sin((x+y*.6)/16)+.082*np.sin((x+y*.6)/8)
    if mat in ('metal','brass','bronze','copper'):
        shade*=.81+.22*np.sin(y*.066+x*.127)+.19*np.sin(y*.026-x*.197)
    if name=='blade':
        shade=np.minimum(1,.73+light)
    if name=='cup':
        shade=.61+.34*light+.19*np.maximum(0,norm[:,1])
    if name=='fruit':
        shade=.63+1.05*light
    if name=='leaf':shade*=1.24
    c*=shade[:,None]
    if mat in ('metal','brass','bronze','copper','ebony','olive','china'):
        h=np.maximum(0,norm@[-.373,.906,-.198])
        gain=174 if mat in ('metal','brass') else 68
        c+=gain*(h[:,None]**64)
    if name=='cup':
        c*=np.clip(.79+z*.005,.66,1)[:,None]
    rgb=np.uint8(np.clip(c,0,255))
    return texture,list(zip(*v.T,*st,*rgb.T,np.full(len(v),255,dtype='uint8')))
def main():
    scene=read_scene()
    tiles={'oak':desk(scene),'patina':plaster(224,224),'linen':textiles(),'tea':brew()}
    for key in ('ebony','cherry','maple','rose','frame'):
        tiles[key]=wood(512,512,list(bytes.fromhex(colours[key])))
    tiles['ceramic']=material.cup()
    tiles['blade']=material.blade()
    tiles['handle']=material.chisel(wood)
    batches=defaultdict(list)
    for name,mat,faces in scene:
        texture,verts=vertex_data(name,mat,faces)
        batches[texture].extend(verts)
    assert set(batches)==set(tiles)
    tiles['oak'].resize((1408,896)).save('art/bench_grain.jpg',quality=95)
    export(Path('art'),{'bench':batches},tiles,filename='bench_game.glb')
    doc,_=read_glb(Path('art/bench_game.glb'))
    assert len(doc['meshes'])==1 and doc['meshes'][0]['name']=='bench'
    assert len(doc['images'])==len(tiles)
    for part in doc['meshes'][0]['primitives']:
        positions=doc['accessors'][part['attributes']['POSITION']]
        assert positions['count']>0 and positions['count']%3==0
        if doc['materials'][part['material']]['name']=='oak':
            assert abs(positions['max'][1]-TOP)<1e-6
            assert positions['max'][0]-positions['min'][0]>=2.4
            assert positions['max'][2]-positions['min'][2]>=1.6
    Path('art/bench_game.glb').replace('game/models/bench.glb')
    print(len(scene),'parts;',sum(len(v) for v in batches.values())//3,'triangles;',len(tiles),'embedded textures')
if __name__=='__main__':main()
