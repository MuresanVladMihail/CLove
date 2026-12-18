"""Painted glaze, burnished steel and varnished apple wood."""
import numpy as np
from PIL import Image,ImageDraw

def cup():
    img=Image.new('RGB',(1024,180),'#f4dfb6')
    d=ImageDraw.Draw(img,'RGBA')
    for v in (9,12,16,146,153):
        d.line([(0,v),(1024,v)],'#244267',3)
    for i in range(8):
        x=i*128+64
        d.line([(x,130),(x,66)],'#244267',6)
        for j in range(4):
            for side in (-1,1):
                y=121-j*16
                dx=(53-j*8)*side
                d.polygon([(x,y),(x+dx*.6,y-5),(x+dx,y-23),(x+dx*.4,y-18)],'#244267')
        d.ellipse((x-8,34,x+8,62),'#244267')
    rng=np.random.default_rng(42)
    for i in range(130):
        x,y=rng.uniform(0,1024),rng.uniform(0,180)
        d.line([(x,y),(x+4,y+11),(x+10,y+13),(x+14,y+23)],(50,37,29,60))
    return img
def chisel(wood):
    v=np.asarray(wood(512,512,[96,41,17]),dtype='f')
    y,x=np.ogrid[:512,:512];t=(x-256)/244
    shine=np.exp(-((t+.43)/.16)**2)*.34+np.exp(-((t+.48)/.048)**2)*.33
    dark=.87+.31*np.exp(-((t+.24)/.54)**2)-.37*np.maximum(0,t)
    c=v*dark[:,:,None]+shine[:,:,None]*[158,146,117]
    return Image.fromarray(np.uint8(np.clip(c,0,255)))
def blade():
    rng=np.random.default_rng(42)
    y,x=np.ogrid[:512,:128]
    t=(x-64)/60
    flecks=rng.normal(size=(512,128))*.06+rng.normal(size=(1,128))*.035
    v=.5+.4*np.exp(-((t+.4)/.55)**2)+.32*np.exp(-((t-.7)/.2)**2)
    v=v+.45*np.exp(-((t+.6+y*.01)/.11)**2)+flecks
    v*=.95+.13*np.sin(y*.084+x*.06)
    return Image.fromarray(np.uint8(np.clip(v[:,:,None]*[189,176,154],0,255)))
