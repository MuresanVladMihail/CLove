"""Pack named meshes with embedded textures and per-vertex lighting into a GLB."""
import struct, io, json

def export(root,meshes,textures, *, filename="aurelia.glb", pixel_art=False):
    doc={"asset":{"version":"2.0","generator":"Aurelia"},"scene":0,"scenes":[{"nodes":[]}],
         "meshes":[],"nodes":[],"buffers":[],"bufferViews":[],"accessors":[],"materials":[],"textures":[],"images":[]}
    if pixel_art:
        doc["samplers"]=[{"magFilter":9728,"minFilter":9986}]
    binary=bytearray()
    def view(buf,stride=0):
        index=len(doc["bufferViews"])
        item={"buffer":0,"byteOffset":len(binary),"byteLength":len(buf)}
        if stride: item["byteStride"]=stride
        doc["bufferViews"].append(item)
        binary.extend(buf)
        binary.extend(bytes(-len(binary)%4))
        return index
    for i,(tag,img) in enumerate(textures.items()):
        blob=io.BytesIO()
        img.save(blob,"PNG")
        doc["images"].append({"bufferView":view(blob.getvalue()),"mimeType":"image/png","name":tag})
        texture={"source":i}
        if pixel_art:
            texture["sampler"]=0
        doc["textures"].append(texture)
        doc["materials"].append({"name":tag,"doubleSided":True,"pbrMetallicRoughness":{"baseColorTexture":{"index":i},"metallicFactor":0}})
    for name,batches in meshes.items():
        prim=[]
        for tag,verts in batches.items():
            raw=bytearray(24*len(verts))
            for i,a in enumerate(verts): struct.pack_into("<5f4B",raw,i*24,*a)
            v=view(raw,24)
            def attr(offset,typ,**kw):
                doc["accessors"].append(dict(bufferView=v,byteOffset=offset,count=len(verts),type=typ,
                                              componentType=5126 if offset<20 else 5121,**kw))
                return len(doc["accessors"])-1
            def bounds(func): return [func(a[i] for a in verts) for i in range(3)]
            part={"attributes":{"POSITION":attr(0,"VEC3",min=bounds(min),max=bounds(max)),
                                "TEXCOORD_0":attr(12,"VEC2"),"COLOR_0":attr(20,"VEC4",normalized=True)}}
            if tag: part["material"]=list(textures).index(tag)
            prim.append(part)
        doc["scenes"][0]["nodes"].append(len(doc["nodes"]))
        doc["nodes"].append({"mesh":len(doc["meshes"]),"name":name})
        doc["meshes"].append({"name":name,"primitives":prim})
    doc["buffers"]=[{"byteLength":len(binary)}]
    data=json.dumps(doc,separators=(',',':')).encode()
    data+=b' '*(-len(data)%4)
    header=struct.pack("<4sIIII",b'glTF',2,28+len(data)+len(binary),len(data),0x4e4f534a)
    (root/filename).write_bytes(header+data+struct.pack("<I4s",len(binary),b'BIN\0')+binary)
