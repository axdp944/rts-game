"""Export approved Apache/DShK art as runtime assemblies and sampled crew poses.

Uses the saved review geometry. Source scenes are never overwritten. Run with
Intermediate/ApacheArtPython/Scripts/python.exe from the workspace root.
"""
import json
import math
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

from review_riverfront_dshk_taliban import setup, pose_team
from create_riverfront_dshk import belt_point, belt_curve

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "SourceAssets/Riverfront/SupportUnits"


def joined(name, objects, pivot=Matrix.Identity(4)):
    deps = bpy.context.evaluated_depsgraph_get()
    temporary = []
    for obj in objects:
        if obj.type not in ("MESH", "CURVE"):
            continue
        data = bpy.data.meshes.new_from_object(obj.evaluated_get(deps), preserve_all_data_layers=True, depsgraph=deps)
        if not data.polygons:
            bpy.data.meshes.remove(data)
            continue
        data.transform(pivot.inverted() @ obj.matrix_world)
        copy = bpy.data.objects.new("Export_" + name, data)
        bpy.context.scene.collection.objects.link(copy)
        temporary.append(copy)
    if not temporary:
        raise RuntimeError(f"No geometry for {name}")
    bpy.ops.object.select_all(action="DESELECT")
    for obj in temporary:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = temporary[0]
    bpy.ops.object.join()
    obj = bpy.context.object
    obj.name = name
    # Drop unused materials left by joining hundreds of authored details.
    bpy.ops.object.material_slot_remove_unused()
    export(name, [obj])
    data = obj.data
    bpy.data.objects.remove(obj, do_unlink=True)
    bpy.data.meshes.remove(data)


def export(name, objects):
    # glTF cannot translate Blender's procedural noise/ramp paint. Preserve the
    # authored paint color as portable PBR instead of exporting a white fallback.
    for material in bpy.data.materials:
        if not material.use_nodes:
            continue
        shader = next((n for n in material.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None)
        if shader:
            base = shader.inputs["Base Color"]
            if base.is_linked and base.links[0].from_node.type not in ("TEX_IMAGE", "VERTEX_COLOR", "ATTRIBUTE"):
                material.node_tree.links.remove(base.links[0])
                base.default_value = material.diffuse_color
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.export_scene.gltf(filepath=str(OUT / f"{name}.glb"), use_selection=True,
        export_format="GLB", export_apply=True, export_animations=False, export_materials="EXPORT",
        export_vertex_color="NAME", export_vertex_color_name="WardrobeColor")
    print("EXPORTED", name, flush=True)


def apache():
    bpy.ops.wm.open_mainfile(filepath=str(ROOT / "SourceAssets/Riverfront/Apache/AH64_Apache.blend"))
    root = bpy.data.objects["AH64_Apache_ART_ROOT"]
    moving = set()
    for suffix, pivot in (("MainRotor", "MainRotor_PIVOT"), ("TailRotor", "TailRotor_PIVOT"), ("Gun", "ChinGun_PIVOT")):
        obj = bpy.data.objects[pivot]
        objects = set(obj.children_recursive)
        moving |= objects
        joined("SM_Apache" + suffix, objects, obj.matrix_world)
    joined("SM_ApacheHull", [o for o in root.children_recursive if o not in moving])


def dshk():
    scene, root, rig = setup(ROOT / "SourceAssets/Riverfront/DShK-M1938/Revisions/SecondPass02/DShK_M1938.blend")
    rig["azimuth"].rotation_euler.z = 0
    rig["elevation"].rotation_euler.y = 0
    bpy.context.view_layer.update()
    pose_team(rig)
    bpy.context.view_layer.update()
    yaw = rig["azimuth"]
    elevation = rig["elevation"]
    recoil = rig["recoil_slide"]
    dynamic = {o for o in root.children_recursive if o.name.startswith(("LoadedBelt.", "EmptyBelt."))}
    dynamic |= {child for obj in list(dynamic) for child in obj.children_recursive}
    crew_objects = {o for role in ("gunner", "loader") for o in [rig[role]["rig"], rig[role]["body"]]}
    joined("SM_DShKTripod", [o for o in root.children_recursive if o not in set(yaw.children_recursive) and o not in crew_objects])
    joined("SM_DShKYoke", [o for o in yaw.children_recursive if o not in set(elevation.children_recursive)], Matrix.Identity(4))
    joined("SM_DShKCradle", [o for o in elevation.children_recursive if o not in set(recoil.children_recursive) and o not in dynamic], elevation.matrix_world)
    joined("SM_DShKGun", recoil.children_recursive, recoil.matrix_world)
    joined("SM_DShKLoader", [rig["loader"]["body"]])
    loaded = bpy.data.objects["LoadedBelt.28"]
    spent = bpy.data.objects["EmptyBelt.00"]
    # Remove hidden-parent scales when exporting the reusable cartridge/link.
    loaded.scale = spent.scale = (1, 1, 1)
    bpy.context.view_layer.update()
    joined("SM_DShKCartridge", loaded.children_recursive, loaded.matrix_world)
    joined("SM_DShKLink", spent.children_recursive, spent.matrix_world)

    gunner = rig["gunner"]
    names = [bone.name for bone in gunner["rig"].pose.bones]
    reflection = Matrix.Diagonal((1, -1, 1, 1))
    samples = []
    for pitch in range(-8, 65, 2):
        for kick in (0, 1):
            elevation.rotation_euler.y = -math.radians(pitch)
            recoil.location.x = -.029 * kick
            bpy.context.view_layer.update()
            pose_team(rig)
            bpy.context.view_layer.update()
            sample = []
            for name in names:
                bone = gunner["rig"].pose.bones[name]
                delta = bone.matrix @ bone.bone.matrix_local.inverted()
                q = (reflection @ delta @ reflection).to_quaternion()
                p = reflection @ bone.head
                sample.append([*(p * 100), q.x, q.y, q.z, q.w])
            samples.append(sample)
    # GLB skin at its unposed bind state; runtime drives the flat sibling joints.
    for bone in gunner["rig"].pose.bones:
        bone.matrix_basis = Matrix.Identity(4)
    gunner["rig"].parent = None
    bpy.context.view_layer.update()
    gunner["body"].name = "SK_DShKGunner"
    export("SK_DShKGunner", [gunner["rig"], gunner["body"]])
    rows = ["// Generated by Tools/export_riverfront_support_units.py. Units: cm, Unreal axes.",
        "#pragma once", "namespace RiverfrontDShKPose {", "struct FJoint { double P[3]; double Q[4]; };",
        "inline const TCHAR* Names[] = {" + ",".join('TEXT('+json.dumps(n)+')' for n in names) + "};",
        f"inline constexpr FJoint Poses[{len(samples)}][{len(names)}] = {{"]
    for sample in samples:
        rows.append("{" + ",".join("{{" + ",".join(f"{v:.7f}" for v in a[:3]) + "},{" + ",".join(f"{v:.7f}" for v in a[3:]) + "}}" for a in sample) + "},")
    rows.extend(["};", "inline const FVector Belt[] = {"])
    for i in range(97):
        p, u = belt_point(i / 96)
        rows.append("{" + ",".join(f"{v:.7f}" for v in (p.x*100, -p.y*100, p.z*100)) + "},")
    rows.extend(["};", "}"])
    (ROOT / "Source/ModernCombatRTS/RiverfrontDShKPose.inl").write_text("\n".join(rows)+"\n", encoding="utf-8")
    (OUT / "runtime-provenance.json").write_text(json.dumps({
        "apache_source": "SourceAssets/Riverfront/Apache/AH64_Apache.blend",
        "dshk_source": "SourceAssets/Riverfront/DShK-M1938/Revisions/SecondPass02/DShK_M1938.blend",
        "crew": "Tools/review_riverfront_dshk_taliban.py setup/pose_team with archived approved wardrobe inputs",
        "gunner_pose_samples": len(samples), "pitch_range_degrees": [-8,64],
        "coordinates": "GLB metres with Unreal import (x,-y,z); pose table centimetres, Unreal axes"
    }, indent=2)+"\n", encoding="utf-8")


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    apache()
    dshk()
