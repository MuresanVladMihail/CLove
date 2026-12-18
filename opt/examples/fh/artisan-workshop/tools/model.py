"""Generate Sculta solids and FH's pattern from one drawing. One drawing unit is 0.6 mm."""
from math import sin, cos, pi
from pathlib import Path
import json
from sculta_asset import evaluate
import sys

U = .0006
names = ['leaf','kite','gem']
profiles = [
    [(42*(1-(i/10)**2),i*8.3) for i in range(-10,11)] +
    [(-42*(1-(i/10)**2),i*8.3) for i in range(9,-10,-1)],
    [(0,-71),(44,0),(0,71),(-44,0)],
    [(0,-44),(28,-10),(28,10),(0,44),(-28,10),(-28,-10)]]
import re
def catalog(folder):
    levels={}
    for path in sorted(folder.glob('*.json')):
        data=json.loads(path.read_text())
        key=data['id']
        assert re.fullmatch('[a-z][a-z0-9_]{0,31}',key) and key not in levels and key not in ('tools','bench','fit','sort','home'), path
        for label in ('title','ro'):
            title=data.get(label,data['title'])
            assert title.strip() and len(title)<=17 and title.isprintable(),path
        pitch=data.get('lidPitch',1.0)
        assert type(pitch) in (float,int) and .85<=pitch<=1.15,path
        assert len(data['wood'])==3 and all(type(v)==int and 0<v<=255 for v in data['wood']),path
        assert data['engraving'] in ('rosette','moth','grove','plain'),path
        design=data['slots']
        assert all(1<=sum(s['shape']==k for s in design)<=4 for k in names),path
        for s in design:
            assert all(type(s[v]) in (int,float) for v in ('x','y')),path
            assert s['shape'] in names and type(s['turn'])==int and 0<=s['turn']<8,path
            assert type(s['sample'])==int and 0<=s['sample']<8,path
        levels[key]=data
    assert levels,'No levels found'
    return levels

levels=catalog(Path('levels'))
drawings={k:[dict(x=s['x'],y=s['y'],turn=s['turn'],kind=names.index(s['shape'])) for s in v['slots']] for k,v in levels.items()}
def dims(*values):
    return ','.join(f'{v*U:.8f}' for v in values)
def solid(points,lo,hi):
    coords=','.join('('+dims(x,-y)+')' for x,y in reversed(points))
    return f'extrude2d([{coords}],z0={lo*U:.7f},z1={hi*U:.7f})'
def place(s):
    a=s['turn']*pi/4
    return [(s['x']+1.022*(x*cos(a)-y*sin(a)),s['y']+1.022*(y*cos(a)+x*sin(a))) for x,y in profiles[s['kind']]]
def verify(design):
    def separated(p,q):
        for path in (p,q):
            for (x,y),(a,b) in zip(path,path[1:]+path[:1]):
                def span(poly):
                    values=[u*(b-y)-v*(a-x) for u,v in poly]
                    return min(values),max(values)
                (lo,hi),(l,h)=span(p),span(q)
                if hi<l or h<lo:return True
        return False
    for i,slot in enumerate(design):
        assert all(max(abs(x),abs(y))<231 for x,y in place(slot))
        for j in range(i):
            assert separated(place(slot),place(design[j])),(i,j)
def build(base,design):
    verify(design)
    lid=f'lid = box({dims(528,528,24)}) | bevel(all,0.003) | move({dims(0,0,-12)})'
    for s in design:
        lid+='\n  | cut('+solid(place(s),-5,2)+')'
    lid+='\n  | mat("walnut",color=(0.43,0.21,0.11))'
    parts=[lid]
    for i,name in enumerate(names):
        parts.append(name+' = '+solid(profiles[i],-5,0)+' | mat("maple",color=(0.89,0.66,0.39))')
    for i,x in enumerate([-154,154]):
        parts.append(f'hinge{i} = box({dims(62,16,12)}) | bevel(all,0.001) | move({dims(x,263,-9)}) | mat("gold",color=(0.82,0.59,0.24))')
    parts.append(f'clasp = box({dims(49,23,11)}) | bevel(all,0.0018) | move({dims(0,-264,-9)}) | mat("gold",color=(0.82,0.59,0.24))')
    path=Path(f"art/{base}.sculta")
    path.write_text('\n'.join(parts)+'\n')
    evaluate(sys.argv[1],base)
if __name__=='__main__':
    for key,design in drawings.items():
        try: verify(design)
        except AssertionError as error:
            raise ValueError(f"{key}: overlapping slots or outside border {error}") from error
    for name,design in drawings.items():
        print(name)
        build(name,design)
    Path('game/pattern.fh').write_text('# Generated from tools/model.py\nlet profiles = '+json.dumps(profiles)+';\n')
    doc=[dict(id=k,lidPitch=lev.get('lidPitch',1.0),slots=drawings[k],preview=[s['sample'] for s in lev['slots']]) for k,lev in levels.items()]
    Path('game/patterns.json').write_text(json.dumps(doc,indent=2)+'\n')
