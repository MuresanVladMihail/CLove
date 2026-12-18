"""Original 2D controls, typography and overlays. Font faces stay on the build Mac."""
from finish import *
from PIL import ImageFont,ImageColor
import colorsys
from ro import strings
romanian=False
localised=False
cream='#ffefd0'; ink='#372113'; green='#174d42'; gold='#e8bd7d'
catalog={}
def init(w,h):
    global im,d,localised
    localised=False
    im=Image.new('RGBA',(w*2,h*2))
    d=ImageDraw.Draw(im)
def save(name):
    if romanian and not localised:return
    if romanian:name='ro_'+name
    im.save(out/(name+'.png'))
    catalog[name]=[im.width//2,im.height//2]
def text(x,y,label,size,fill=cream,style='sans',anchor='mm',track=0):
    global localised
    if romanian and label in strings:
        localised=True
        label=strings[label]
    serif=style in ['serif','italic']
    face='/System/Library/Fonts/'+('Supplemental/Baskerville.ttc' if serif else 'Avenir Next.ttc')
    f=ImageFont.truetype(face,2*size,index={'italic':2,'serif':0,'sans':5,'bold':2}[style])
    maxw=im.width-48
    if anchor=='lm':maxw=im.width-4*x if x==5 else im.width-2*x-104
    while f.getlength(label)+track*2*len(label)>maxw and size>12:
        size-=1; f=f.font_variant(size=size*2)
    if not track:
        d.text((x*2,y*2),label,fill,font=f,anchor=anchor)
        return
    x=x*2-(sum(f.getlength(c) for c in label)+2*track*(len(label)-1))/2
    for c in label:
        d.text((x,y*2),c,fill,font=f,anchor='lm')
        x+=f.getlength(c)+2*track
def line(pts,c,w=1):
    d.line([(2*x,2*y) for x,y in pts],c,round(2*w),joint='curve')
def poly(pts,c):
    d.polygon([(2*x,2*y) for x,y in pts],fill=c)
def rect(x,y,w,h,r,c,b=None,t=1):
    d.rounded_rectangle((2*x,2*y,2*(x+w),2*(y+h)),2*r,c,b,round(t*2))
def shadow(blur=6,dy=5):
    global d
    mask=im.getchannel('A').filter(ImageFilter.GaussianBlur(2*blur)).point(lambda c:c*.58)
    base=Image.new('RGBA',im.size,(26,9,3,0))
    base.paste((26,9,3,255),(0,2*dy),mask)
    base.alpha_composite(im)
    im.paste(base)
    d=ImageDraw.Draw(im)
def star(x,y,r,c,n=8):
    for i in range(n):
        a=i*pi*2/n
        def p(h,w):return x+h*sin(a)+w*cos(a),y-h*cos(a)+w*sin(a)
        poly([p(.1*r,0),p(.52*r,.14*r),p(r,0),p(.52*r,-.14*r)],c)
def card(w,h,fill=green):
    init(w+32,h+32)
    rect(16,19,w,h,12,'#321c10')
    rect(16,16,w,h,12,fill,gold)
    rect(21,21,w-10,h-10,8,None,'#ad8857',.5)
    shadow()
def menu():
    init(510,290)
    star(255,29,25,gold)
    for i in (-1,1):
        line([(255+37*i,29),(255+111*i,29)],gold)
        star(255+114*i,29,4,gold,4)
    text(255,104,'Artisan',94,cream,'serif')
    text(255,192,'Workshop',91,cream,'serif')
    text(255,266,'WOOD INLAY',15,gold,'bold',track=5)
    shadow(5,3);save('brand')
    for i,(name,title,copy) in enumerate([('full','Full Craft','Sort, sand and fit the pieces'),('creative','Creative','Start with prepared veneers')]):
        card(390,91,[cream,green][i])
        c=[ink,cream][i]; a=['#93542b',gold][i]
        text(100,48,title,32,c,'serif','lm')
        text(100,80,copy,16,c,'sans','lm')
        line([(373,55),(380,62),(373,69)],a,2)
        line([(84,38),(84,85)],a,.6)
        if i:star(53,61,23,a)
        else:
            for j in range(3):
                y=54+j*7
                line([(34,y),(53,y+10),(72,y)],a,2)
            line([(34,54),(53,44),(72,54)],a,2)
        save(name)
    init(1280,800)
    y,x=np.mgrid[0:800,0:1280]
    v=Image.fromarray(np.uint8(145*np.exp(-((x-341)/340)**2-((y-374)/380)**2)+27))
    im=Image.new('RGBA',(1280,800),(29,10,5,0))
    im.putalpha(v)
    im.save(out/'shade.png')
    catalog['shade']=[1280,800]
def buttons():
    for name,label,w in [('back','Menu',116),('turn','Rotate 45°',163),('undo','Undo',119),('prep','Sand',116),('skip','Assemble',164),('new','New session',180),('edit','Keep editing',185),('oil','Varnish',145),('bare','Leave natural',192),('done','Done',114),('resume','Resume',150),('restart','Main menu',161),('gallery','My work',168),('continueWork','Continue',195),('openWork','Open',145),('returnHome','Back',116),('remove','Remove',138),('redo','Redo',108),('removeYes','Remove',151),('cancel','Cancel',130),('mix','Mix',92),('photo','Save PNG',152),('again','Sort again',160),('finish','Finish',145)]:
        card(w,54,green if name in ['turn','skip','oil','done','resume','finish','continueWork','openWork'] else '#38251cfb')
        text(16+w/2,43,label,19,cream,'bold')
        save(name)
    init(92,92)
    rect(16,16,60,60,30,'#322219',gold)
    for i,h in enumerate([7,13,9,5]):
        rect(34+i*7,46-h,3,2*h,1.5,cream)
    shadow();save('sound')
    for name,label in {'sort':'Sort by shape','sand':'Prepare the wood','controls':'Controls','collection':'My work','deleteTitle':'Remove this piece?','audio':'Workshop sounds','mixTitle':'Mix a stain','paused':'Session paused','sorted':'Pieces sorted'}.items():
        init(610,93)
        text(305,46,label,44,cream,'serif')
        shadow(4,3);save(name)
    for name,label in {
        'drag':'Choose a piece, then drag it or tap a recess.',
        'rotate':'Turn the piece to match the angle of the recess.',
        'selected':'Choose a stain, rotate or fit the piece. Tap it again to turn.',
        'wrong':'Try a recess with the same outline.',
        'occupied':'That recess is filled. Select its piece to lift it.',
        'placed':'Recolour this piece or drag it back to the tray.',
        'sortedHint':'Sort another set or take these pieces to the sanding bench.',
        'drop':'Move each piece to the tray with the matching outline.',
        'sandHint':'Rub across each row to smooth the grain, or go straight to assembly.',
        'finishHint':'Brush the lid by hand, or choose Done to keep the wood bare.',
        'wetHint':'Brush along the grain. Varnish or Done will smooth the whole coat.',
        'coatHint':'Inspect the sheen or choose Leave natural to remove the varnish.',
        'ready':'Every piece fits. Change a colour or choose Finish.',
        'end':'You can return to this piece from My work.',
        'warning':'This removes the piece from your collection.',
        'wrongBin':'Look for a tray with the same outline.',
        'savedHint':'The workbench is saved in My work.',
        'failed':'Could not save. This session is only in memory.',
        'helpSelect':'Select a piece and press H for a hint.',
        'guidance':'The outlines show matching shapes. Rotate to align.',
        'unsaved':'No changes yet.',
        'turnHint':'Scroll to turn the piece while you drag.',
        'easyFit':'Release to set the piece in place.',
        'emptyHint':'Choose a piece to start.',
        'viewOnly':'Click the lid to return. Press P to save a photo.',
        'photoSaved':'Photo saved in Pictures.',
        'photoError':'Could not save the photo. Check access to Pictures.',
        'target':'Select a loose piece to fit here.',
        'customHint':'Choose a hue, then adjust the lightness and saturation.',
        'startHint':'Select a piece before choosing a stain.'}.items():
        value=strings.get(label,label) if romanian else label
        width=min(850,40+round(ImageFont.truetype('/System/Library/Fonts/Avenir Next.ttc',36,index=5).getlength(value)/2))
        init(width+32,66)
        rect(12,9,width+8,46,23,'#29170eed')
        text(16+width/2,32,label,18)
        save(name)
    for name,label in [('fx','Wood & tools'),('ambient','Ambience'),('music','Music')]:
        init(180,46);text(5,23,label,19,cream,'bold','lm');save(name)
def polish():
    global localised
    for key,lev in levels.items():
        name='title_'+key
        label=lev['title']
        if romanian:label=lev.get('ro',label)
        init(610,93)
        text(305,46,label,44,cream,'serif')
        localised=romanian
        shadow(4,3);save(name)
        init(232,68)
        rect(6,7,220,53,26,'#2c1a12ed','#c19156',1)
        text(116,33,label,min(26,330//len(label)),cream,'serif')
        localised=romanian
        shadow(3,2);save(name+'Tag')
    for key,sign in [('prev',-1),('next',1)]:
        init(74,74)
        rect(12,12,50,50,25,'#322219',gold)
        line([(37-sign*4,28),(37+sign*5,37),(37-sign*4,46)],cream,2)
        shadow(4,3);save(key)
    for name,label in [('draft','In progress'),('final','Finished'),('recentLabel','YOUR MIXES'),('sample','PATTERN')]:
        init(250,40)
        text(125,20,label,14 if label.isupper() else 19,cream,'bold',track=2 if label.isupper() else 0)
        shadow(3,2);save(name)
    for name,label in [('pauseNote','Your work is saved in My work.'),('shelve','You can come back to this piece later.')]:
        init(480,52);text(240,26,label,18);save(name)
    for name,label in [('muteMusic','Mute  ·  M'),('unmuteMusic','Play  ·  M'),('rewind','Restart song')]:
        card(150,54,'#38251cfb')
        text(91,43,label,17,cream,'bold')
        save(name)
    init(510,46)
    for sign in (-1,1):
        line([(255+sign*116,23),(255+sign*174,23)],'#ad8857')
        star(255+sign*185,23,6,gold,4)
    text(255,24,'Maple Waltz',28,gold,'italic')
    save('score')
    for enabled in (True,False):
        init(83,83)
        rect(14,14,55,55,28,green if enabled else '#322219',gold)
        line([(35,48),(35,34),(51,30),(51,45)],cream,2.1)
        line([(35,37),(51,33)],cream,2)
        for x,y in [(31,49),(47,46)]:
            d.ellipse((2*x-9,2*y-7,2*x+9,2*y+7),fill=cream)
        if not enabled:
            line([(28,29),(55,56)],ink,6)
            line([(28,29),(55,56)],gold,2.4)
        shadow(4,3);save('musicOn' if enabled else 'musicOff')
    for label in ('RO','EN','?'):
        init(83,83)
        rect(14,14,55,55,28,'#322219',gold)
        text(41,42,label,23 if label=='?' else 16,cream,'bold')
        shadow(4,3);save('guide' if label=='?' else label)
    init(538,277)
    for i,(key,hint) in enumerate([('Click or drag','Select and place a piece'),('Wheel or R','Rotate a loose piece'),('Z  /  Y','Undo or redo'),('H','Highlight matching slots'),('F','Full screen'),('Esc','Pause or go back')]):
        y=23+46*i
        text(115,y,key,18,gold,'bold')
        text(369,y,hint,18,cream)
        if i<5:line([(22,y+22),(516,y+22)],'#52675a',.6)
    save('quick')
    init(84,84)
    rect(12,12,60,60,30,'#322219',gold)
    for sx in (-1,1):
        for sy in (-1,1):
            line([(42+sx*6,42+sy*13),(42+sx*13,42+sy*13),(42+sx*13,42+sy*6)],cream,2)
    shadow();save('inspect')
def props():
    global im
    card(590,432,'#243b32');save('sheet')
    card(568,286,'#243b32');save('short')
    init(650,650)
    rect(62,66,526,528,9,'#231006')
    shadow(18,16);save('boxshade')
    init(558,558)
    y,x=np.mgrid[:1056,:1056]
    a=16+51*np.exp(-((x+.61*y-515)/130)**2)+26*np.exp(-((x+.61*y-759)/51)**2)
    im=Image.new('RGBA',(1056,1056),(255,234,184))
    im.putalpha(Image.fromarray(a.astype('uint8')))
    im.save(out/'gloss.png');catalog['gloss']=[528,528]
    init(96,96)
    rect(6,6,84,84,42,'#263e32',gold,2)
    star(48,48,36,gold);im.resize((128,128)).save('game/icon.png')
    init(80,80)
    rect(12,12,56,56,28,None,cream,2)
    save('swatchRing')
    init(72,72)
    rect(12,15,48,48,24,'#1b100b')
    rect(12,12,48,48,24,'#fffdf4','#fff4cc',2)
    shadow(3,3);save('swatch')
    init(468,184)
    for i in range(468):
        line([(i,0),(i,184)],tuple(int(255*v) for v in colorsys.hsv_to_rgb(i/468,1,1)),2)
    save('spectrum')
    init(468,184)
    y,x=np.mgrid[0:368,0:936]
    alpha=1-x/935*(1-y/367)
    col=(255*(1-x/935)*(1-y/367)/np.maximum(alpha,1e-6)).astype('uint8')
    im=Image.fromarray(np.dstack([col,col,col,(alpha*255).astype('uint8')]))
    save('sv')
    init(104,104)
    rect(10,10,84,84,42,None,cream,3);rect(14,14,76,76,38,None,ink,2)
    save('reticle')
    im=Image.new('RGBA',(1024,1024))
    d=ImageDraw.Draw(im)
    rect(38,38,436,436,99,'#4e2c20',gold,6)
    rect(60,60,392,392,80,green,gold,2)
    star(256,256,186,gold)
    im.save('art/Workshop.icns')
if __name__=='__main__':
    menu();buttons();props();polish()
    romanian=True
    menu();buttons();polish()
    for i in range(3):
        catalog['face'+str(i)]=catalog['ring'+str(i)]=[200,200]
    Path('game/sizes.json').write_text(json.dumps(catalog,indent=1)+'\n')
