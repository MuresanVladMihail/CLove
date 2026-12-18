"""Ornamental line work on the two alternative Sculta lids."""
from math import sin,cos,pi

def engrave(name,line,ring):
    gold='#ecc586'
    honey='#c18b49'
    def dot(x,y,r=2):
        ring(x,y,r,1,gold,gold)
    def star(x,y,r):
        for i in range(4):
            a=i*pi/2
            line([(x-sin(a)*r,y+cos(a)*r),(x+cos(a)*2,y+sin(a)*2),(x+sin(a)*r,y-cos(a)*r)],1)
        dot(x,y,2)
    def curve(*points,w=1.5):
        def at(t,ps):
            if len(ps)==1:return ps[0]
            return at(t,[(x*(1-t)+a*t,y*(1-t)+b*t) for (x,y),(a,b) in zip(ps,ps[1:])])
        line([at(j/48,points) for j in range(49)],w)
    def leaf(x,y,dx,dy):
        for side in (-1,1):
            curve((x,y),(x+dx*.5-side*dy*.4,y+dy*.5+side*dx*.4),(x+dx,y+dy),w=1)
        line([(x,y),(x+dx*.82,y+dy*.82)],.7)
    for s in (-1,1):
        for h in (-1,1):
            star(208*s,208*h,12)
            line([(220*s,140*h),(220*s,220*h),(140*s,220*h)],.7)
        if name=='moth':
            curve((s*5,-71),(s*18,-145),(s*82,-133),(s*106,-185))
            for j in range(7):
                x=12+j*4
                y=-90-5*j
                line([(s*x,y),(s*(x-2),y-13)],1)
            dot(s*106,-185,3)
            curve((s*11,-42),(s*55,-212),(s*207,-203),(s*217,-56),w=2)
            curve((s*12,-28),(s*80,-199),(s*218,-131),(s*189,-56),w=.9)
            curve((s*11,-20),(s*118,-56),(s*130,-173),(s*202,-86))
            curve((s*12,-9),(s*68,-67),(s*76,-22),(s*202,28))
            star(s*164,-97,17)
            ring(s*164,-97,22,1)
            for x,y in [(205,-139),(185,-154),(152,-170),(119,-179),(194,12),(149,39),(131,57)]:
                dot(s*x,y)
            curve((s*12,18),(s*121,-65),(s*175,108),(s*117,196),w=1.8)
            curve((s*15,38),(s*95,213),(s*157,137),(s*126,63))
            curve((s*12,57),(s*42,103),(s*21,202),(s*52,202))
            star(s*122,170,11)
            for j in range(12):dot(s*(39+2*sin(j*.46)),117+6*j,1.3)
            curve((0,-58),(s*31,-15),(s*9,88),(0,128),w=2.3)
        else:
            curve((0,197),(s*4,51),(s*7,-137),(0,-204),w=2.3)
            curve((0,185),(s*36,145),(s*119,137),(s*187,62),w=2)
            curve((0,111),(s*69,28),(s*188,8),(s*183,-124),w=1.6)
            curve((0,12),(s*91,-91),(s*109,-165),(s*75,-203),w=1.5)
            curve((0,-12),(s*30,-90),(s*95,-101),(s*145,-183))
            for y in (22,150):
                curve((0,y),(s*69,y-45),(s*105,y-89),(s*155,y-161))
            for x,y,dx,dy in [(21,163,36,-8),(20,163,8,-35),(152,93,43,-5),(155,91,5,39),
                              (172,-42,-26,-29),(179,-61,27,-26),(181,-90,-16,-35),
                              (91,-162,15,-44),(92,-151,-21,-29),(72,48,-34,-10),
                              (103,26,-9,-35),(102,26,38,-3),(5,-88,16,-24)]:
                leaf(s*x,y,s*dx,dy)
            for x,y in [(51,21),(100,-115),(147,24),(189,115),(65,180)]:
                ring(s*x,y,6,1,gold,honey)
                dot(s*x-1,y-2,1.5)
            star(55*s,185,10)
    if name=='moth':
        ring(0,-62,12,2,gold,honey)
        for i in range(11):
            y=i*13-36
            w=11-i*.6
            curve((-w,y),(0,y+11),(w,y))
        star(0,164,18)
        for y in (139,190,202):dot(0,y)
        ring(0,-165,20,1.2,gold)
        curve((0,-185),(-16,-170),(-8,-148),(17,-155),w=3)
    else:
        for i in range(7):dot(0,114-i*39,3)
        for y in (-206,193):star(0,y,14)
