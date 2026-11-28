"""Seat the approved US infantry meshes in the Apache and fit flight helmets.

Body, faces and clothing come from the repository's approved Rocketbox-derived
US infantry bundle. Field headgear/backpacks are removed. The seated meshes are
baked as static cockpit art, preserving UVs and original texture maps.
"""

from pathlib import Path
from zipfile import ZipFile
import math

import bmesh
import bpy
from mathutils import Matrix,Quaternion,Vector

ROOT=Path(__file__).resolve().parents[1]
SOURCE=ROOT/"Tools/RiverfrontUSInfantryArt.zip"
EXTRACT=ROOT/"Intermediate/ApacheFlightCrewSources"


def inputs():
    EXTRACT.mkdir(parents=True,exist_ok=True)
    names=("SK_USInfantry.glb","SM_USHead02.glb","SM_USHead07.glb",
           "T_Face02.png","T_Face07.png","T_Uniform_PFC.png","Microsoft-Rocketbox.txt")
    with ZipFile(SOURCE) as archive:
        for name in names:
            dest=EXTRACT/name
            if not dest.exists():
                dest.write_bytes(archive.read(name))
        notice=ROOT/"SourceAssets/Riverfront/Apache/Microsoft-Rocketbox.txt"
        notice.write_bytes(archive.read("Microsoft-Rocketbox.txt"))
    return EXTRACT


def textured(api,name,path,rough=.8):
    mat=api.material(name,(1,1,1),rough=rough)
    image=bpy.data.images.load(str(path),check_existing=True)
    image.pack()
    node=mat.node_tree.nodes.new("ShaderNodeTexImage")
    node.image=image
    mat.node_tree.links.new(node.outputs["Color"],mat.node_tree.nodes.get("Principled BSDF").inputs["Base Color"])
    return mat


def import_body(api,role,x,hip_z,cloth,gear):
    before=set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(EXTRACT/"SK_USInfantry.glb"))
    added=set(bpy.data.objects)-before
    rig=next(o for o in added if o.type=="ARMATURE")
    body=next(o for o in added if o.type=="MESH" and any(m and m.name.startswith("Uniform") for m in o.data.materials))
    ruck=body.vertex_groups["Ruck"].index
    remove={v.index for v in body.data.vertices if any(g.group==ruck and g.weight>.5 for g in v.groups)}
    bm=bmesh.new();bm.from_mesh(body.data);bm.verts.ensure_lookup_table()
    bmesh.ops.delete(bm,geom=[v for v in bm.verts if v.index in remove],context="VERTS")
    bm.to_mesh(body.data);bm.free()
    for i,mat in enumerate(body.data.materials):
        body.data.materials[i]=cloth if mat.name.startswith("Uniform") else gear
    lean=Quaternion((0,1,0),-.03)
    def joint(name,location,rotation=None):
        bone=rig.data.bones[name]
        rotation=rotation or Quaternion((1,0,0),0)
        rig.pose.bones[name].matrix=Matrix.Translation(Vector(location))@(rotation@bone.matrix_local.to_quaternion()).to_matrix().to_4x4()
    joint("Pelvis",(0,0,0))
    joint("Torso",(0,0,0),lean)
    joint("Ruck",(-.22,0,.33),lean)
    for suffix,side in (("L",1),("R",-1)):
        hip=Vector((0,side*.108,0))
        knee=Vector((.43,side*.108,.01))
        ankle=Vector((.55,side*.108,-.40))
        joint("Thigh"+suffix,hip,Vector((0,0,-1)).rotation_difference((knee-hip).normalized()))
        joint("Shin"+suffix,knee,Vector((0,0,-1)).rotation_difference((ankle-knee).normalized()))
        shoulder=lean@Vector((.03,side*.215,.40))
        direction=(Vector((.22,side*.26,.17))-shoulder).normalized()
        elbow=shoulder+direction*.255
        hand=Vector((.56,side*.15,.24))
        joint("Arm"+suffix,shoulder,Vector((0,0,-1)).rotation_difference(direction))
        joint("Fore"+suffix,elbow,Vector((0,0,-1)).rotation_difference((hand-elbow).normalized()))
    bpy.context.view_layer.update()
    deps=bpy.context.evaluated_depsgraph_get()
    data=bpy.data.meshes.new_from_object(body.evaluated_get(deps),preserve_all_data_layers=True,depsgraph=deps)
    obj=bpy.data.objects.new(f"Crew {role} US infantry body",data)
    bpy.context.scene.collection.objects.link(obj)
    obj.location=(x,0,hip_z)
    obj["source_asset"]="Tools/RiverfrontUSInfantryArt.zip:SK_USInfantry.glb"
    for old in added:
        bpy.data.objects.remove(old,do_unlink=True)
    api.PARTS.append(obj)
    return lean


def import_face(api,role,face_id,head,lean,mat):
    before=set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(EXTRACT/f"SM_USHead{face_id}.glb"))
    added=set(bpy.data.objects)-before
    obj=next(o for o in added if o.type=="MESH" and any(m and m.name.startswith("Face") for m in o.data.materials))
    face_indices={i for i,m in enumerate(obj.data.materials) if m.name.startswith("Face")}
    bm=bmesh.new();bm.from_mesh(obj.data)
    bmesh.ops.delete(bm,geom=[f for f in bm.faces if f.material_index not in face_indices],context="FACES")
    bm.to_mesh(obj.data);bm.free()
    obj.data.materials.clear();obj.data.materials.append(mat)
    for polygon in obj.data.polygons:
        polygon.material_index=0
    obj.parent=None
    obj.name=f"Crew {role} US infantry face"
    obj.location=head
    obj.rotation_euler=lean.to_euler()
    obj["source_asset"]=f"Tools/RiverfrontUSInfantryArt.zip:SM_USHead{face_id}.glb / Face primitive"
    for other in added:
        if other!=obj:
            bpy.data.objects.remove(other,do_unlink=True)
    api.PARTS.append(obj)


def flight_helmet(api,role,head,olive,dark):
    x,y,z=head
    profile=[(.025,-.012,.117,.115),(.075,-.010,.139,.130),(.145,-.015,.137,.128),
             (.205,-.022,.112,.106),(.250,-.025,.061,.065),(.270,-.025,.002,.002)]
    sides=32
    vertices=[(x+cx+rx*math.cos(i*math.tau/sides),y+ry*math.sin(i*math.tau/sides),z+zz)
              for zz,cx,rx,ry in profile for i in range(sides)]
    faces=[]
    for j in range(len(profile)-1):
        for i in range(sides):
            a=(i+.5)*math.tau/sides
            if math.cos(a)>.48 and (profile[j][0]+profile[j+1][0])*.5<.14:
                continue
            faces.append((j*sides+i,j*sides+(i+1)%sides,(j+1)*sides+(i+1)%sides,(j+1)*sides+i))
    obj=api.mesh(f"Crew {role} flight helmet",vertices,faces,olive)
    for polygon in obj.data.polygons:polygon.use_smooth=True
    mod=obj.modifiers.new("Flight helmet shell thickness","SOLIDIFY");mod.thickness=.004
    api.box(f"Crew {role} raised visor housing",(x+.107,0,z+.177),(.065,.220,.069),olive,.023)
    api.box(f"Crew {role} raised visor edge",(x+.143,0,z+.162),(.012,.204,.026),dark,.010)
    for side in (-1,1):
        api.uv(f"Crew {role} helmet ear shell",(x-.017,side*.128,z+.067),(.055,.025,.075),olive)
        api.uv(f"Crew {role} helmet ear seal",(x-.017,side*.111,z+.052),(.048,.014,.061),dark)
    api.line(f"Crew {role} flight microphone",[(x-.025,-.147,z+.05),(x+.072,-.14,z-.005),(x+.14,-.080,z-.027)],.006,dark)
    api.uv(f"Crew {role} microphone capsule",(x+.14,-.080,z-.027),(.013,.010,.010),dark)
    api.line(f"Crew {role} sight support",[(x+.02,-.135,z+.126),(x+.138,-.052,z+.110)],.008,dark)
    api.box(f"Crew {role} helmet sight",(x+.148,-.045,z+.106),(.035,.039,.028),dark,.006)
    return obj


def build_flight_crew(api,olive,dark,steel):
    source=inputs()
    cloth=textured(api,"Crew US infantry uniform",source/"T_Uniform_PFC.png")
    gear=api.material("Crew US infantry equipment",(.15,.16,.12),rough=.8)
    node=gear.node_tree.nodes.new("ShaderNodeVertexColor");node.layer_name="Color"
    gear.node_tree.links.new(node.outputs["Color"],gear.node_tree.nodes.get("Principled BSDF").inputs["Base Color"])
    gear.node_tree.links.new(node.outputs["Alpha"],gear.node_tree.nodes.get("Principled BSDF").inputs["Roughness"])
    helmet=api.material("Crew flight helmet finish",(.12,.14,.09),.15,.58)
    belt=api.material("Crew flight harness",(.22,.23,.15),rough=.9)
    cushion=api.material("Crew flight seat",(.027,.034,.029),rough=.86)
    for role,face_id,x,hip_z in (("rear pilot","02",.95,2.62),("front crew","07",2.53,2.25)):
        lean=import_body(api,role,x,hip_z,cloth,gear)
        head=Vector((x,0,hip_z))+lean@Vector((.018,0,.57))
        face=textured(api,f"Crew US infantry face {face_id}",source/f"T_Face{face_id}.png",.72)
        import_face(api,role,face_id,head,lean,face)
        flight_helmet(api,role,head,helmet,dark)
        api.box(f"Crew {role} seat cushion",(x-.015,0,hip_z-.175),(.47,.47,.10),cushion,.04)
        api.box(f"Crew {role} seat back",(x-.18,0,hip_z+.18),(.13,.48,.65),cushion,.055)
        api.box(f"Crew {role} headrest",(x-.19,0,head.z+.06),(.12,.25,.19),cushion,.025)
        for side in (-1,1):
            api.line(f"Crew {role} flight harness",[(x+.09,side*.12,hip_z+.47),(x+.21,side*.07,hip_z+.10)],.016,belt)
        api.box(f"Crew {role} harness buckle",(x+.22,0,hip_z+.10),(.020,.075,.045),steel,.004)
