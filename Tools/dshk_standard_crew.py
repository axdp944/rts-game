"""Reuse the current approved textured infantry and its actual skinning rig."""
from pathlib import Path
from zipfile import ZipFile

import bpy
from mathutils import Matrix,Vector

ROOT=Path(__file__).resolve().parents[1]
SOURCE=ROOT/"Tools/RiverfrontUSInfantryArt.zip"
EXTRACT=ROOT/"Intermediate/DShKStandardInfantrySources"
INPUTS=("SK_USInfantry.glb","SM_USHead02.glb","SM_USHead07.glb","T_Face02.png","T_Face07.png",
        "T_Uniform_PFC.png","T_Helmet.png","Microsoft-Rocketbox.txt")


def prepare():
    EXTRACT.mkdir(parents=True,exist_ok=True)
    with ZipFile(SOURCE) as archive:
        for name in INPUTS:
            dest=EXTRACT/name
            if not dest.exists():dest.write_bytes(archive.read(name))
        (ROOT/"SourceAssets/Riverfront/DShK-M1938/Microsoft-Rocketbox.txt").write_bytes(archive.read("Microsoft-Rocketbox.txt"))


def texture(api,name,path):
    mat=api.material(name,(1,1,1),rough=.82)
    node=mat.node_tree.nodes.new("ShaderNodeTexImage")
    node.image=bpy.data.images.load(str(path),check_existing=True)
    node.image.pack()
    mat.node_tree.links.new(node.outputs["Color"],mat.node_tree.nodes.get("Principled BSDF").inputs["Base Color"])
    return mat


def materials(api):
    prepare()
    cloth=texture(api,"DShK crew standard infantry uniform",EXTRACT/"T_Uniform_PFC.png")
    helmet=texture(api,"DShK crew standard infantry helmet cover",EXTRACT/"T_Helmet.png")
    gear=api.material("DShK crew standard infantry equipment",(.2,.2,.2),rough=.82)
    color=gear.node_tree.nodes.new("ShaderNodeVertexColor");color.layer_name="Color"
    bs=gear.node_tree.nodes.get("Principled BSDF")
    gear.node_tree.links.new(color.outputs["Color"],bs.inputs["Base Color"])
    gear.node_tree.links.new(color.outputs["Alpha"],bs.inputs["Roughness"])
    faces={i:texture(api,f"DShK crew standard infantry face {i}",EXTRACT/f"T_Face{i}.png") for i in ("02","07")}
    return {"cloth":cloth,"cover":helmet,"gear":gear,"faces":faces}


def create(api,role,hips,yaw,mats,root,empty):
    actor=empty(f"Crew_{role}_ROOT",root,hips)
    actor.rotation_euler.z=yaw
    torso=empty(f"Crew_{role}_TORSO",actor)
    head=empty(f"Crew_{role}_HEAD",torso,(.018,0,.57))
    before=set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(EXTRACT/"SK_USInfantry.glb"))
    imported=set(bpy.data.objects)-before
    rig=next(o for o in imported if o.type=="ARMATURE")
    body=next(o for o in imported if o.type=="MESH" and any(m and m.name.startswith("Uniform") for m in o.data.materials))
    rig.name=f"Crew_{role}_STANDARD_RIG"
    rig.parent=actor
    rig.matrix_parent_inverse=Matrix.Identity(4)
    rig.location=(0,0,0);rig.rotation_euler=(0,0,0)
    body.name=f"Crew {role} standard infantry body"
    body["source_asset"]="Tools/RiverfrontUSInfantryArt.zip:SK_USInfantry.glb"
    for i,mat in enumerate(body.data.materials):
        body.data.materials[i]=mats["cloth"] if mat.name.startswith("Uniform") else mats["gear"]
    for obj in imported:
        if obj not in (rig,body):bpy.data.objects.remove(obj,do_unlink=True)
    api.PARTS.append(body)
    face_id="02" if role=="gunner" else "07"
    before=set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(EXTRACT/f"SM_USHead{face_id}.glb"))
    imported=set(bpy.data.objects)-before
    skull=next(o for o in imported if o.type=="MESH" and any(m and m.name.startswith("Face") for m in o.data.materials))
    skull.name=f"Crew {role} standard infantry head"
    skull.parent=head;skull.matrix_parent_inverse=Matrix.Identity(4)
    skull.location=(0,0,0);skull.rotation_euler=(0,0,0)
    for i,mat in enumerate(skull.data.materials):
        skull.data.materials[i]=mats["faces"][face_id] if mat.name.startswith("Face") else mats["cover"] if mat.name.startswith("Cover") else mats["gear"]
    skull["source_asset"]=f"Tools/RiverfrontUSInfantryArt.zip:SM_USHead{face_id}.glb"
    for obj in imported:
        if obj!=skull:bpy.data.objects.remove(obj,do_unlink=True)
    api.PARTS.append(skull)
    arms=[]
    for side in (-1,1):
        upper=empty(f"Crew {role} upper arm {side}",torso)
        fore=empty(f"Crew {role} forearm {side}",torso)
        upper.rotation_mode="QUATERNION";fore.rotation_mode="QUATERNION"
        arms.append((side,upper,fore))
    rest={bone.name:bone.matrix_local.to_quaternion().to_matrix().to_4x4() for bone in rig.data.bones}
    for bone in rig.pose.bones:bone.rotation_mode="QUATERNION"
    return {"actor":actor,"torso":torso,"head":head,"arms":arms,"rig":rig,"body":body,"rest":rest}


def drive(actor,frame=None):
    torso=actor["torso"].matrix_basis.copy()
    desired={"Pelvis":Matrix.Identity(4),"Torso":torso,"Ruck":torso@Matrix.Translation((-.22,0,.33))}
    for side,upper,fore in actor["arms"]:
        suffix="L" if side>0 else "R"
        desired["Arm"+suffix]=torso@upper.matrix_basis
        desired["Fore"+suffix]=torso@fore.matrix_basis
        hip=Vector((0,side*.108,0));knee=Vector((.025,side*.15,-.43));ankle=Vector((-.025,side*.17,-.86))
        for name,start,end in (("Thigh"+suffix,hip,knee),("Shin"+suffix,knee,ankle)):
            rotation=Vector((0,0,-1)).rotation_difference((end-start).normalized())
            desired[name]=Matrix.Translation(start)@rotation.to_matrix().to_4x4()
    for name,matrix in desired.items():
        bone=actor["rig"].pose.bones[name]
        bone.matrix=matrix@actor["rest"][name]
        if frame is not None:
            bone.keyframe_insert("location",frame=frame)
            bone.keyframe_insert("rotation_quaternion",frame=frame)


def static_bake(body,actor):
    deps=bpy.context.evaluated_depsgraph_get()
    data=bpy.data.meshes.new_from_object(body.evaluated_get(deps),preserve_all_data_layers=True,depsgraph=deps)
    obj=bpy.data.objects.new(body.name+" posed static export",data)
    bpy.context.scene.collection.objects.link(obj)
    obj.parent=actor
    obj.matrix_parent_inverse=Matrix.Identity(4)
    obj.matrix_world=body.matrix_world.copy()
    return obj
