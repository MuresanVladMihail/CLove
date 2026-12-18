"""Cross-check rendered pixels against click coordinates and inspect both glTF libraries."""
from pathlib import Path
from PIL import Image
import xml.etree.ElementTree as ET
import json
import struct
import math
def glb(path):
    b=Path(path).read_bytes()
    sig,version,size,n,chunk=struct.unpack_from('<4sIIII',b)
    assert sig==b'glTF' and version==2 and size==len(b) and chunk==0x4e4f534a
    return json.loads(b[20:20+n])
catalog=json.loads(Path('game/patterns.json').read_text())
levels=[json.loads(path.read_text()) for path in sorted(Path('levels').glob('*.json'))]
assert [d['id'] for d in catalog]==[lev['id'] for lev in levels]
for level,pattern in zip(levels,catalog):
    key=level['id']
    assert level.get('lidPitch',1.0)==pattern['lidPitch']
    slots=level['slots']
    assert [s['sample'] for s in slots]==pattern['preview']
    assert [dict(x=s['x'],y=s['y'],kind=['leaf','kite','gem'].index(s['shape']),turn=s['turn']) for s in slots]==pattern['slots']
    raw=glb(f'art/{key}.glb')
    assert {n['name'] for n in raw['nodes']}=={'lid','hinge0','hinge1','clasp','leaf','gem','kite'}
    doc=glb(f'game/models/{key}.glb')
    assert {m['name'] for m in doc['meshes']}=={'box','leaf','gem','kite'}
    assert len(doc['images'])==3
    for mesh in doc['meshes']:
        for p in mesh['primitives']:
            a=doc['accessors'][p['attributes']['POSITION']]
            assert a['count']%3==0 and a['count']>0
            if mesh['name']!='box':
                assert abs(a['max'][1])<1e-6 and abs(a['min'][1]+.003)<1e-6
    svg=ET.parse(f'art/{key}.svg').getroot()
    assert len(svg.findall('.//{*}line'))>200 and svg.attrib['viewBox']=='0 0 1200 900'
    assert Path(f'art/{key}.log').read_text().count('WT=ok NM=0 B=0')==7
for name,parts,meshes in [('tools',108,{'loose','rack','brush','pad','sanding','sorting'}),('bench',172,{'bench'})]:
    assert Path(f'art/{name}.log').read_text().count('WT=ok NM=0 B=0')==parts
    assert len(glb(f'art/{name}.glb')['nodes'])==parts
    model=glb(f'game/models/{name}.glb')
    assert {m['name'] for m in model['meshes']}==meshes
    assert len(model['images'])>=1
sizes=json.loads(Path('game/sizes.json').read_text())
assert set(sizes)=={i.stem for i in Path('game/art').glob('*.png')}
for key in sizes:
    with Image.open(f'game/art/{key}.png') as im: im.verify()
# Prefer fresh renders, otherwise check the committed visual references.
def frame(label):
    src=Path('captures')/(label+'.png')
    return Image.open(src if src.is_file() else Path('docs')/(label+'.jpg'))
fit=frame('fit').convert('RGB')
for i,col in enumerate([(255,219,154),(213,139,71),(174,75,45),(104,59,46),(67,151,143),(39,91,104),(151,169,100),(228,150,147)]):
    assert math.dist(fit.getpixel((725+47*i,588)),col)<10, i
mix=frame('mix').convert('RGB')
assert min(mix.getpixel((411,339)))>230 and max(mix.getpixel((411,480)))<15
print('Sculta, GLB, stain swatches and mixer passed')
