from io import BytesIO
from pathlib import Path
import json
import math
import random
import struct

from PIL import Image, ImageDraw, ImageFilter


def cube():
    faces = (
        ((-.5,-.5,.5),(.5,-.5,.5),(.5,.5,.5),(-.5,.5,.5),(0,0,1)),
        ((.5,-.5,-.5),(-.5,-.5,-.5),(-.5,.5,-.5),(.5,.5,-.5),(0,0,-1)),
        ((.5,-.5,.5),(.5,-.5,-.5),(.5,.5,-.5),(.5,.5,.5),(1,0,0)),
        ((-.5,-.5,-.5),(-.5,-.5,.5),(-.5,.5,.5),(-.5,.5,-.5),(-1,0,0)),
        ((-.5,.5,.5),(.5,.5,.5),(.5,.5,-.5),(-.5,.5,-.5),(0,1,0)),
        ((-.5,-.5,-.5),(.5,-.5,-.5),(.5,-.5,.5),(-.5,-.5,.5),(0,-1,0)),
    )
    result = [[],[],[],[]]
    for quad in faces:
        start = len(result[0]) // 3
        for point, uv in zip(quad[:4], ((0,0),(1,0),(1,1),(0,1))):
            result[0].extend(point)
            result[1].extend(quad[4])
            result[2].extend(uv)
        result[3].extend((start,start+1,start+2,start,start+2,start+3))
    return result


def cylinder(segments=12, top=1):
    result = [[],[],[],[]]
    for side in range(segments):
        a = 2 * math.pi * side / segments
        b = 2 * math.pi * (side + 1) / segments
        ra, rb = .5, .5
        p = ((math.cos(a)*ra,-.5,math.sin(a)*ra),
             (math.cos(b)*rb,-.5,math.sin(b)*rb),
             (math.cos(b)*top,.5,math.sin(b)*top),
             (math.cos(a)*top,.5,math.sin(a)*top))
        start = len(result[0]) // 3
        for point in p:
            result[0].extend(point)
            result[1].extend((point[0],.1,point[2]))
        result[2].extend((side/segments,0,(side+1)/segments,0,
                          (side+1)/segments,1,side/segments,1))
        result[3].extend((start,start+1,start+2,start,start+2,start+3))
        bottom = len(result[0]) // 3
        result[0].extend((0,-.5,0,*p[1],*p[0]))
        result[1].extend((0,-1,0,0,-1,0,0,-1,0))
        result[2].extend((.5,.5,1,0,0,0))
        result[3].extend((bottom,bottom+1,bottom+2))
        if top:
            cap = len(result[0]) // 3
            result[0].extend((0,.5,0,*p[3],*p[2]))
            result[1].extend((0,1,0,0,1,0,0,1,0))
            result[2].extend((.5,.5,0,1,1,1))
            result[3].extend((cap,cap+1,cap+2))
    return result


def octahedron():
    points = ((0,1,0),(1,0,0),(0,0,1),(-1,0,0),(0,0,-1),(0,-1,0))
    faces = ((0,1,2),(0,2,3),(0,3,4),(0,4,1),
             (5,2,1),(5,3,2),(5,4,3),(5,1,4))
    result = [[],[],[],[]]
    for tri in faces:
        start = len(result[0]) // 3
        for index in tri:
            p = points[index]
            length = math.sqrt(sum(value*value for value in p))
            result[0].extend(p)
            result[1].extend(value/length for value in p)
            result[2].extend(((p[0]+1)*.5,(p[2]+1)*.5))
        result[3].extend((start,start+1,start+2))
    return result


def pack_texture(kind):
    rng = random.Random(8173 + kind)
    size = 128
    image = Image.new("RGB", (size,size))
    draw = ImageDraw.Draw(image)
    palettes = [
        ((91,103,130),(121,132,155),(72,82,111),(147,150,164)),
        ((174,131,73),(226,184,112),(136,91,57),(246,209,133)),
        ((40,103,96),(67,144,119),(31,75,82),(98,181,145)),
        ((138,73,70),(193,101,85),(94,64,89),(226,146,103)),
        ((40,119,148),(49,166,173),(31,76,123),(101,215,190)),
        ((255,201,117),(255,232,175),(232,119,105),(255,245,209)),
        ((59,128,87),(82,163,101),(46,96,82),(137,196,117)),
    ]
    colors = palettes[kind]
    draw.rectangle((0,0,size-1,size-1), fill=colors[0])
    for gy in range(8):
        for gx in range(8):
            x, y = gx * 16, gy * 16
            color = colors[rng.randrange(len(colors))]
            draw.rectangle((x+1,y+1,x+14,y+14), fill=color)
            light = tuple(min(255,int(c*1.14)) for c in color)
            shadow = tuple(int(c*.69) for c in color)
            draw.line((x+1,y+1,x+14,y+1), fill=light)
            draw.line((x+1,y+1,x+1,y+14), fill=light)
            draw.line((x+1,y+14,x+14,y+14), fill=shadow)
            if rng.randrange(3) == 0:
                draw.ellipse((x+5, y+5, x+9, y+9), fill=light)
    return image


def scene():
    root = Path(__file__).resolve().parent / "assets"
    root.mkdir(parents=True, exist_ok=True)
    random.seed(4711)
    meshes = [cube(), cylinder(12,0), cylinder(12,1), octahedron()]
    names = ("Moonstone block", "Spire", "Citadel round tower", "Crystal")
    mesh_doc, accessors, views, binary = [], [], [], bytearray()

    def add_view(data, target):
        while len(binary) % 4: binary.append(0)
        offset = len(binary)
        binary.extend(data)
        result = len(views)
        views.append(dict(buffer=0, byteOffset=offset, byteLength=len(data), target=target))
        return result

    def add_mesh(vertices):
        position, normal, uv, indices = vertices
        pos_bytes = struct.pack("<" + "f"*len(position), *position)
        normal_bytes = struct.pack("<" + "f"*len(normal), *normal)
        uv_bytes = struct.pack("<" + "f"*len(uv), *uv)
        index_bytes = struct.pack("<" + "H"*len(indices), *indices)
        loc = []
        for data, kind, count, target in ((pos_bytes,"VEC3",len(position)//3,34962),
                                           (normal_bytes,"VEC3",len(normal)//3,34962),
                                           (uv_bytes,"VEC2",len(uv)//2,34962),
                                           (index_bytes,"SCALAR",len(indices),34963)):
            view = add_view(data,target)
            accessor = len(accessors)
            entry = dict(bufferView=view,componentType=5123 if target==34963 else 5126,
                         count=count,type=kind)
            if kind == "VEC3" and data == pos_bytes:
                triples = list(zip(position[0::3],position[1::3],position[2::3]))
                entry["min"] = [min(p[i] for p in triples) for i in range(3)]
                entry["max"] = [max(p[i] for p in triples) for i in range(3)]
            accessors.append(entry)
            loc.append(accessor)
        mesh_doc.append(dict(name=names[len(mesh_doc)],primitives=[dict(
            attributes=dict(POSITION=loc[0],NORMAL=loc[1],TEXCOORD_0=loc[2]),
            indices=loc[3],material=0)]))
        return len(mesh_doc)-1

    # Each geometry is stored once. Scene instances reuse those indexed buffers.
    for index, geometry in enumerate(meshes):
        add_mesh(geometry)
        mesh_doc[-1]["primitives"][0]["material"] = min(index,3)

    nodes = [dict(name="Atelier in the clouds",children=[])]
    def place(name, mesh, position, scale, rotation=0, parent=0):
        index = len(nodes)
        nodes.append(dict(name=name,mesh=mesh,translation=list(position),scale=list(scale),
                          rotation=[0,math.sin(rotation/2),0,math.cos(rotation/2)]))
        nodes[parent]["children"].append(index)
        return index

    place("Floating basalt crown",1,(0,-3.0,0),(12.6,5.8,12.6),parent=0)
    place("Carved lower plinth",2,(0,-1.65,0),(9.4,.7,9.4),parent=0)
    place("Stone gallery",0,(0,-1.13,0),(14,.55,14),parent=0)
    place("Moss cloister",0,(0,-.82,0),(13.8,.12,13.8),parent=0)
    place("Outer silver rim",1,(0,-1.43,0),(9.7,.18,9.7),parent=0)

    # The inner cloister frames a small central observatory.
    for side in range(4):
        angle = side*math.pi/2
        for i in range(8):
            t = -3.0 + i*.86
            x,z = 5.15*math.sin(angle)+t*math.cos(angle), 5.15*math.cos(angle)-t*math.sin(angle)
            material = 3 if (i+side)%5==0 else 0
            place(f"Cloister pier {side+1}.{i+1}",material,(x,-.06,z),(.5,1.5,.5),angle,parent=0)
        place(f"Gallery lintel {side+1}",1,(0,.79,5.15),(.48,.3,6),angle,parent=0)

    # Central tower with stepped blue roofs, inset arcade and a beacon.
    place("Observatory base",0,(0,-.08,0),(3.7,.7,3.7),parent=0)
    place("Observatory drum",2,(0,1.05,0),(2.55,2.2,2.55),parent=0)
    for side in range(12):
        angle=side*math.pi/6
        x,z=1.30*math.sin(angle),1.30*math.cos(angle)
        place(f"Arcade column {side+1}",3,(x,.97,z),(.18,.72,.18),angle,parent=0)
    place("Observatory lantern",3,(0,2.48,0),(.88,1.02,.88),parent=0)
    for level in range(3):
        place(f"Roof ring {level+1}",1,(0,2.02+level*.55,0),(3.25-level*.67,.22,3.25-level*.67),parent=0)
    place("Lantern pinnacle",1,(0,3.39,0),(.54,.85,.54),parent=0)
    place("Guiding crystal",3,(0,4.03,0),(.48,.67,.48),parent=0)

    # Four towers with a gallery between them form the recognizable skyline.
    for side in range(4):
        angle=side*math.pi/2
        x,z=4.18*math.sin(angle),4.18*math.cos(angle)
        place(f"Corner watchtower {side+1}",2,(x,.12,z),(1.36,2.05,1.36),angle,parent=0)
        place(f"Parapet {side+1}",1,(x,1.12,z),(1.68,.2,1.68),angle,parent=0)
        place(f"Prism crown {side+1}",1,(x,1.54,z),(1.13,.75,1.13),angle,parent=0)
        place(f"Watchfire {side+1}",3,(x,2.10,z),(.19,.39,.19),angle,parent=0)

    for side in range(4):
        angle=side*math.pi/2
        x,z=2.35*math.sin(angle),2.35*math.cos(angle)
        place(f"Glass arcade {side+1}",0,(x,.05,z),(.36,1.34,4.85),angle,parent=0)
        place(f"Rose window {side+1}",3,(x*.82,.17,z*.82),(.38,.47,.38),angle,parent=0)

    # Stepped bridge, engraved lanterns and a pair of terraces.
    for i in range(7):
        place(f"Processional step {i+1}",0,(0,-.47+i*.14,-4.3-i*.54),(2.7,.18,.58),parent=0)
    for i in range(12):
        angle=i*math.pi/6
        x,z=3.15*math.sin(angle),3.15*math.cos(angle)
        place(f"Path light {i+1}",3,(x,-.16,z),(.15,.24,.15),angle,parent=0)

    # Low-poly groves and deliberately repeated glTF nodes.
    for i in range(8):
        angle=i*math.pi/4+.18
        x,z=7.05*math.sin(angle),7.05*math.cos(angle)
        place(f"Juniper trunk {i+1}",2,(x,-.30,z),(.34,1,.34),angle,parent=0)
        place(f"Juniper canopy {i+1}",1,(x,.62,z),(.95,1.85,.95),angle,parent=0)
        place(f"Canopy tip {i+1}",1,(x,1.55,z),(.54,1.1,.54),angle,parent=0)

    # Compact homes follow the curved island edge to emphasize scale.
    for i in range(12):
        angle=i*math.pi/6
        x,z=5.2*math.sin(angle),5.2*math.cos(angle)
        place(f"Outer house {i+1}",0,(x,-.2,z),(.72,.8,.72),angle,parent=0)
        place(f"House roof {i+1}",1,(x,.27,z),(.88,.32,.88),angle,parent=0)

    # All channels are small and embedded so the showcase works offline.
    base_images=[]
    for kind in range(4):
        stream=BytesIO()
        pack_texture(kind if kind < 4 else 0).save(stream,format="PNG",optimize=True)
        base_images.append(stream.getvalue())
    material_colors=((.86,.91,.94,1),(.56,.69,.98,1),(.52,.85,.63,1),(1,.79,.48,1))
    materials=[]
    for index,color in enumerate(material_colors):
        factors=dict(baseColorFactor=color,baseColorTexture=dict(index=index),
                     metallicFactor=(.2,.48,.08,.68)[index],
                     roughnessFactor=(.72,.29,.8,.32)[index])
        material = dict(name=("Moonstone","Azure enamel","Moss jade","Warm brass")[index],
                        pbrMetallicRoughness=factors, doubleSided=True)
        if index == 3:
            material["extensions"] = {"KHR_materials_unlit": {}}
        materials.append(material)
    # Perceptible roughness, gentle bump, baked contact shading and a warm
    # emissive atlas make the same scene useful for GL and software previews.
    maps=[]
    rough=Image.new("RGB",(128,128),(0,147,0))
    normal=Image.new("RGB",(128,128),(128,128,255))
    occlusion=Image.new("RGB",(128,128),(224,224,224))
    emission=Image.new("RGB",(128,128),(0,0,0))
    pen=ImageDraw.Draw(emission)
    for y in range(8):
        for x in range(8):
            if (x*3+y*5)%7==0:
                pen.rectangle((x*16+5,y*16+5,x*16+10,y*16+10),fill=(255,193,102))
    for image in (rough,normal,occlusion,emission):
        stream=BytesIO()
        image.save(stream,format="PNG",optimize=True)
        maps.append(stream.getvalue())
    raw_images=[*base_images,*maps]
    images=[]
    textures=[]
    for index,data in enumerate(raw_images):
        view=add_view(data,None)
        images.append(dict(bufferView=view,mimeType="image/png"))
        textures.append(dict(source=index))
    for index,material in enumerate(materials):
        material["normalTexture"]=dict(index=5,scale=.3)
        material["occlusionTexture"]=dict(index=6,strength=.7)
        material["emissiveTexture"]=dict(index=7)
        if index==3:
            material["emissiveFactor"]=[.22,.1,.035]
    doc=dict(asset=dict(version="2.0",generator="Castrel Engine · glTF Gallery"),
             extensionsUsed=["KHR_materials_unlit"],scene=0,
             scenes=[dict(name="The Cloudstep Observatory",nodes=[0])],
             nodes=nodes,meshes=mesh_doc,materials=materials,images=images,
             textures=textures,samplers=[dict(magFilter=9729,minFilter=9987,
               wrapS=10497,wrapT=10497)],buffers=[dict(byteLength=len(binary))],
             bufferViews=views,accessors=accessors)
    encoded=json.dumps(doc,separators=(",",":"),ensure_ascii=False).encode()
    encoded+=b" "*((4-len(encoded)%4)%4)
    binary.extend(b"\0"*((4-len(binary)%4)%4))
    total=12+8+len(encoded)+8+len(binary)
    glb=(struct.pack("<III",0x46546C67,2,total)+struct.pack("<II",len(encoded),0x4e4f534a)+encoded+
         struct.pack("<II",len(binary),0x004e4942)+binary)
    (root/"cloudstep.glb").write_bytes(glb)
    sky=Image.new("RGB",(2048,1024))
    draw=ImageDraw.Draw(sky)
    for y in range(1024):
        t=y/1023
        if t<.5:
            q=t*2
            a,b=(12,19,45),(75,65,116)
        else:
            q=(t-.5)*2
            a,b=(75,65,116),(243,166,120)
        color=tuple(int(a[i]*(1-q)+b[i]*q) for i in range(3))
        draw.line((0,y,2047,y),fill=color)
    halo=Image.new("RGBA",sky.size)
    halo_draw=ImageDraw.Draw(halo)
    halo_draw.ellipse((1470,414,1778,722),fill=(255,190,125,62))
    halo=halo.filter(ImageFilter.GaussianBlur(68))
    sky=Image.alpha_composite(sky.convert("RGBA"),halo)
    sun=ImageDraw.Draw(sky)
    sun.ellipse((1596,500,1620,524),fill=(255,220,167,255))
    rng=random.Random(207)
    for _ in range(240):
        x,y=rng.randrange(2048),rng.randrange(32,464)
        r=rng.choice((1,1,1,2))
        sun.ellipse((x,y,x+r,y+r),fill=(205,220,255,rng.randrange(90,235)))
    sky.convert("RGB").save(root/"dusk.png",quality=94)
    print(f"wrote {root/'cloudstep.glb'} ({len(glb):,} bytes, {len(nodes)} nodes)")


if __name__=="__main__":
    scene()
