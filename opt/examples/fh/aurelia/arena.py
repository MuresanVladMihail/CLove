"""Station 07 combat yard. Positions and dimensions are metres, forward is -Z."""
import json
from terrace import ROOT, Mesh, textures, export, deck, meadow, water, stack, cloudbank


def facade(m, box):
    x,y,z = box["p"]
    w,h,d = box["half"]
    front = z+d
    m.box("porcelain",x,y,z,2*w,2*h,2*d)
    for height, band, mat in ((.35,.7,"marine"),(1,.48,"flame"),(4.95,.35,"flame"),(5.42,.3,"marine")):
        m.box(mat,x,height,z,2*w+.035,band,2*d+.04)
    for col in (1.4,5.25,10,14.95):
        m.box("deck",col,2.88,front,.32,5.23,.3)
        m.box("porcelain",col,2.88,front+.16,.22,5.23,.04)
    for col in (6.6,8.7,11.35,13.55):
        m.box("marine",col,2.3,front,2.01,4.58,.15)
        m.box("glass",col,3.8,front+.08,1.66,.94,.06)
        m.box("deck",col,1.61,front+.08,1.61,2.87,.06)
        m.box("flame",col,1,front+.126,1.6,.41,.044)
        for vent in range(4):
            m.box("marine",col,2.34+.14*vent,front+.12,1.13,.062,.032)
        m.box("reef",col,4.5,front+.14,.77,.1,.13)
    for row,line in enumerate(("1110111","1010001","1010010","1010010","1110010")):
        for i,bit in enumerate(line):
            if bit=="1":
                m.box("marine",2.2+i*.4,3.85-row*.4,front+.05,.4,.4,.08)
    m.patch("deck",8.5,.018,-2.5,15,5)
    for i in range(14):
        m.patch("flame",2+i,.023,-.4,.62,.18)
    for x in (4,13.8):
        m.box("marine",x,7.88,-13,.17,4,.17)
        m.box("porcelain",x,9.25,-13,.18,.7,.18)
        m.box("flame",x,9.87,-13,.23,.26,.23)
        for y in (8,8.48):
            m.box("deck",x,y,-13,1.55,.09,.13)
    m.box("flame",5.2,9.2,-13,2.3,.99,.1)
    m.box("porcelain",4.45,9.2,-12.94,.26,.98,.05)


def crate(m, box):
    x,h,z=box["p"]
    a,_,b=box["half"]
    m.patch("fern",x,.014,z,2*a+.42,2*b+.39,.71)
    m.box("marine",x,h,z,2*a,2*h,2*b)
    m.box("porcelain",x,h+.05,z,2*a-.22,2*h-.46,2*b+.05)
    m.box("flame",x,h*1.41,z,2*a+.01,.33,2*b+.061)
    for s in (-1,1):
        m.box("deck",x+s*(a-.23),h,z,.19,2*h+.02,2*b+.093)
        for side in (-1,1):
            m.box("marine",x+s*.74,h*.78,z+side*b,.24,.18,.118)
    for col in range(4):
        m.box("marine",x-.37+col*.25,h*.66,z,.116,.065,2*b+.06)


def yard(m, scene):
    water(m)
    meadow(m)
    deck(m)
    cloudbank(m)
    for box in scene["boxes"]:
        kind = box["kind"]
        if kind=="wall":
            facade(m,box)
        elif kind=="cover":
            crate(m,box)
        elif kind=="ridge":
            x,y,z=box["p"]
            w,h,d=box["half"]
            stack(m,x,z,2*w,2*d,h*2)
    for rock in ((18,6,6,7,9),(20,13,9,10,11),(20,23,9,11,7),(-6,-18,8,7,8),
                 (-12,-23,6,6,6),(5,-24,14,9,7),(-27,-9,7,8,5),(-23,-4,4,5,3),
                 (-19,21,6,5,3),(-13,32,8,8,5),(11,38,10,11,8),(-1,37,8,9,7)):
        stack(m,*rock)
    for x,y,z in ((-19,13,-30),(-4,15,-51),(19,11,-32),(-30,9,9)):
        for dx,dy,w,h in ((0,0,18,1),(-1,1,12,1.6),(-3,2,5,1.8),(9,-.6,9,.3)):
            m.box("cloud",x+dx,y+dy,z,w,h,4)
    x,_,z=scene["lift"]["foot"]
    for mat,width,y in (("marine",3,.03),("gold",2.68,.04),("glass",2.44,.05)):
        m.patch(mat,x,y,z,width,width)
    for s in (-1,1):
        m.box("gold",x+s*1.25,2.8,-4.75,.18,5.6,.24)
        for i in range(3):
            m.patch("reef",x+s*.18*i,.06,z+.17*i,.21,.19)
    for i in range(4):
        m.patch("sand",3,.012,23+i*3,2.5,3)


def porter(m,visor):
    # Chunky cargo frame with two raised hooks and a separate cannon.
    m.box("rubber",0,.1,0,.78,.85,.58)
    m.box("fern",0,.26,.03,.91,.7,.63)
    m.box("fern",0,.72,.03,.77,.4,.57)
    m.box("rubber",0,.709,.325,.69,.27,.11)
    m.box(visor,0,.72,.391,.55,.124,.035)
    m.box("porcelain",0,.91,.08,.56,.05,.38)
    m.box("marine",0,.28,-.38,1.03,.22,.21)
    for s in (-1,1):
        m.box("flame",s*.43,.46,-.35,.093,1.04,.115)
        m.box("marine",s*.43,.975,-.38,.13,.114,.28)
        m.box("fern",s*.514,.31,0,.22,.35,.52)
        m.box("rubber",s*.518,.05,.09,.152,.39,.39)
        m.box("meadow",s*.56,.31,.265,.123,.114,.04)
        m.box("marine",s*.227,-.46,0,.23,.56,.32)
        m.box("fern",s*.227,-.625,.05,.29,.34,.45)
        m.box("rubber",s*.227,-.851,.073,.33,.17,.56)
        m.box("porcelain",s*.633,.35,.01,.013,.21,.057)
    m.box("marine",-.51,.02,.43,.32,.32,.64)
    m.box("rubber",-.51,.02,.75,.22,.23,.21)
    m.box(visor,-.51,.02,.86,.116,.103,.02)
    m.box("flame",0,.11,.342,.66,.14,.054)
    m.box("porcelain",.15,.22,.37,.11,.26,.025)


def weapon(m,flash):
    # Origin at the shoulder. The muzzle runs along -Z.
    coat="flame"
    m.box("rubber",0,0,-.52,.138,.152,.59)
    m.box("marine",0,.054,-.52,.156,.085,.425)
    m.box(coat,0,.038,-.54,.169,.103,.302)
    m.box("deck",0,-.044,-.52,.142,.054,.349)
    m.box("marine",0,.015,-.365,.174,.159,.059)
    m.box("rubber",0,.058,-.359,.119,.122,.085)
    m.box("glass",0,.067,-.313,.097,.067,.014)
    for i in range(4):
        mat="reef"
        m.box(mat,-.032+i*.021,.066,-.304,.014,.038,.006)
        m.box("marine",-.086,.042,-.627+i*.043,.013,.033,.02)
    for s in (-1,1):
        m.box("marine",s*.053,.114,-.434,.023,.072,.054)
        m.box("reef",s*.053,.137,-.405,.012,.017,.007)
        m.box("deck",s*.056,.015,-.774,.032,.105,.147)
    m.box("rubber",0,.1,-.622,.046,.032,.206)
    m.box("marine",0,.12,-.725,.038,.075,.033)
    m.box("gold",0,.153,-.707,.023,.018,.01)
    m.box("marine",0,.018,-.878,.089,.092,.183)
    m.box(coat,0,.019,-.921,.114,.114,.039)
    m.box("rubber",-.054,-.09,-.663,.109,.115,.18)
    m.box("porcelain",-.076,-.131,-.636,.1,.096,.159)
    if flash:
        glow="gold"
        m.box(glow,0,.018,-1.056,.14,.15,.192)
        for i in range(3):
            m.box(glow,-.055*i,.071+i*.05,-1.08,.069,.075,.06)
        m.box("foam",-.06,.078,-.99,.1,.104,.062)


def scanner(m,heat,flash):
    """Same scanner dimensions as generate.py, with the approved palette and four heat cells."""
    m.box("marine",0,-.04,.02,.22,.21,.43)
    m.box("porcelain",0,.035,.01,.228,.151,.41)
    m.box("flame",0,.052,-.15,.236,.153,.092)
    m.box("flame",0,.074,.152,.246,.174,.159)
    m.box("rubber",0,.165,.184,.128,.021,.055)
    for x in (-.092,.092):
        m.box("deck",x,.157,.186,.035,.022,.097)
    m.box("rubber",0,.08,.24,.191,.129,.054)
    m.box("glass",0,.08,.269,.153,.076,.013)
    for i in range(4):
        m.box("gold" if i<heat else "reef",-.05+.034*i,.08,.278,.021,.041,.013)
    m.box("deck",-.12,.021,0,.019,.035,.14)
    for i in range(3):
        m.box("deck",0,.117,-.049+i*.038,.168,.026,.016)
    m.box("rubber",0,.109,.002,.112,.021,.18)
    m.box("reef",0,.123,.002,.046,.01,.125)
    m.box("rubber",0,-.14,.209,.179,.182,.123)
    m.box("porcelain",0,-.225,.249,.217,.132,.148)
    m.box("flame",0,-.307,.275,.223,.142,.159)
    if flash:
        for i in range(4):
            m.box("reef",0,.08+i*.045,-.225-i*.051,.18-i*.04,.094,.088)
        m.box("foam",-.043,.12,-.221,.084,.093,.075)


def generate():
    palette=json.loads((ROOT/"data/palette.json").read_text())
    scene=json.loads((ROOT/"data/scenes/arena.json").read_text())
    images=textures(palette)
    meshes={}
    def new(key):
        mesh=Mesh(images,palette["texelsPerMeter"])
        meshes[key]=mesh.batches
        return mesh
    yard(new("yard"),scene)
    new("sky").box("cloud",0,0,0,203,203,203)
    for visor in ("reef","gold","petals","flame","rubber"):
        porter(new("porter_"+visor),visor)
    for flash in (True,False):
        suffix = "_fire" if flash else ""
        weapon(new("riveter"+suffix),flash)
        for heat in range(5):
            scanner(new("arc"+str(heat)+suffix),heat,flash)
    for name,mat in (("bolt","flame"),("nail","gold"),("pulse","reef")):
        m=new(name)
        m.box(mat,0,0,0,.075,.075,.68)
        m.box("foam",0,0,-.25,.092,.092,.18)
    for name,mat in (("spark","gold"),("splash","reef"),("dust","sandstone")):
        m=new(name)
        for i in range(6):
            m.box(mat,((i*3)%7-3)*.08,(i*.08),.09*(i%3),.062,.116,.062)
    new("mark").box("rubber",0,0,0,.09,.09,.09)
    new("footprint").patch("fern",0,.022,0,1.19,.85,.57)
    export(ROOT,meshes,images,filename="arena.glb",pixel_art=True)


if __name__=="__main__":
    generate()
