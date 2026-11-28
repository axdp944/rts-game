"""Adapt the wardrobe skin to the joint pivots driven by the Riverfront runtime."""
from pathlib import Path

import bpy
from mathutils import Quaternion, Vector

from create_riverfront_opfor_squad import INPUTS, SOLDIERS, SOURCE, export_glb
from dshk_taliban_crew import FORWARD, UP, create, rotation_from, transform


def runtime_body(tag, outfit, path):
    original = create(tag, tag, None, inputs=INPUTS, wardrobe=outfit, close_hands=True)
    rest = original["rest"]
    hip = Vector((0,0,.92))
    look = Vector((.018,0,1.49))
    move_body = transform(rest["Hips"], hip, Quaternion())
    move_head = transform(rest["Head"], look, Quaternion())
    rigid = {
        "Hips": ("Pelvis", hip, move_body),
        "Spine": ("Torso", hip, move_body),
        "Spine1": ("Torso", hip, move_body),
        "Spine2": ("Torso", hip, move_body),
        "Neck": ("Torso", hip, move_body),
        "Head": ("Head", look, move_head),
    }

    def chain(bones, pivots, joints, hint):
        for bone, child, start, end, joint in zip(bones, bones[1:], pivots, pivots[1:], joints):
            orient = rotation_from(rest[child]-rest[bone], end-start, hint, FORWARD)
            rigid[bone] = (joint, start, transform(rest[bone], start, orient))

    for side, suffix, sign in (("Left", "L", 1), ("Right", "R", -1)):
        shoulder = Vector((.03,sign*.215,1.32))
        elbow = shoulder - UP*.255
        wrist = elbow - UP*.255
        upper = Vector((0,sign*.108,.92))
        knee = upper - UP*.43
        ankle = knee - UP*.36
        arm_chain = [side+name for name in ("Arm","ForeArm","Hand")]
        leg_chain = [side+name for name in ("UpLeg","Leg","Foot")]
        chain(arm_chain, (shoulder, elbow, wrist), ("Arm"+suffix,"Fore"+suffix), -UP)
        chain(leg_chain, (upper, knee, ankle), ("Thigh"+suffix,"Shin"+suffix), FORWARD)
        fore = rigid[side+"ForeArm"][2].to_quaternion()
        rigid[side+"Hand"] = ("Fore"+suffix, elbow, transform(rest[side+"Hand"], wrist, fore))
        rigid[side+"Shoulder"] = ("Torso", hip, move_body)
        rigid[side+"Foot"] = ("Shin"+suffix, knee, transform(rest[side+"Foot"], ankle, Quaternion()))

    bindings = {}
    for index,name in enumerate(original["bones"]):
        if name in rigid:
            bindings[name] = rigid[name]
        elif name.startswith(("LeftHand","RightHand")):
            joint,location,bind = rigid[name.split("Hand")[0]+"Hand"]
            bindings[name] = (joint,location,bind @ original["curl"][index])
        else:
            parent = original["parents"][index]
            bindings[name] = bindings[original["bones"][parent]] if parent >= 0 else rigid["Hips"]

    body = original["body"]
    old_rig = original["rig"]
    for name,bone in old_rig.pose.bones.items():
        bone.matrix = bindings[name][2] @ bone.bone.matrix_local
    bpy.context.view_layer.update()
    dependency_graph = bpy.context.evaluated_depsgraph_get()
    mesh = bpy.data.meshes.new_from_object(body.evaluated_get(dependency_graph), preserve_all_data_layers=True,
                                         depsgraph=dependency_graph)
    weights = []
    for vertex in body.data.vertices:
        combined = {}
        for influence in vertex.groups:
            joint = bindings[body.vertex_groups[influence.group].name][0]
            combined[joint] = combined.get(joint,0) + influence.weight
        weights.append(combined)
    bpy.data.objects.remove(body, do_unlink=True)
    bpy.data.objects.remove(old_rig, do_unlink=True)

    armature = bpy.data.armatures.new("Riverfront OPFOR runtime")
    rig = bpy.data.objects.new("OpforRig", armature)
    bpy.context.collection.objects.link(rig)
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    joints = {joint:position for joint,position,_ in rigid.values()}
    for name,position in joints.items():
        bone = armature.edit_bones.new(name)
        bone.head, bone.tail = position, position+UP*.04
    bpy.ops.object.mode_set(mode="OBJECT")
    mesh_obj = bpy.data.objects.new(path.stem, mesh)
    bpy.context.collection.objects.link(mesh_obj)
    mesh_obj.parent = rig
    groups = {name:mesh_obj.vertex_groups.new(name=name) for name in joints}
    for index,weight in enumerate(weights):
        for joint,value in weight.items():
            groups[joint].add([index],value,"REPLACE")
    skin = mesh_obj.modifiers.new("OPFOR runtime pivots", "ARMATURE")
    skin.object = rig
    export_glb(path, (rig,mesh_obj))
    bpy.data.objects.remove(mesh_obj, do_unlink=True)
    bpy.data.objects.remove(rig, do_unlink=True)


if __name__ == "__main__":
    folder = SOURCE/"Runtime"
    folder.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    for index,(tag, outfit, *_) in enumerate(SOLDIERS,1):
        runtime_body(tag, outfit, folder/f"SK_OPFOR_{index:02}.glb")
