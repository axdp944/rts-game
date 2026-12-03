"""Seat four approved US infantry meshes as UH-60 Black Hawk flight crew and door gunners.

Reuses the repository's approved Rocketbox-derived US infantry bundle
(Tools/RiverfrontUSInfantryArt.zip). Backpacks and infantry helmets are removed;
seated bodies are posed and baked as static art preserving UVs and textures, then
fitted with aviation helmets, raised visors, ear seals, microphones, and harnesses.
"""

from pathlib import Path
from zipfile import ZipFile
import math

import bmesh
import bpy
from mathutils import Euler, Matrix, Quaternion, Vector

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "Tools/RiverfrontUSInfantryArt.zip"
EXTRACT = ROOT / "Intermediate/BlackHawkCrewSources"


def inputs():
    EXTRACT.mkdir(parents=True, exist_ok=True)
    names = (
        "SK_USInfantry.glb",
        "SM_USHead01.glb",
        "SM_USHead03.glb",
        "SM_USHead05.glb",
        "SM_USHead08.glb",
        "T_Face01.png",
        "T_Face03.png",
        "T_Face05.png",
        "T_Face08.png",
        "T_Uniform_SGT.png",
        "T_Uniform_SPC.png",
        "Microsoft-Rocketbox.txt",
    )
    with ZipFile(SOURCE) as archive:
        for name in names:
            dest = EXTRACT / name
            if not dest.exists():
                dest.write_bytes(archive.read(name))
        out_dir = ROOT / "SourceAssets/Riverfront/BlackHawk"
        out_dir.mkdir(parents=True, exist_ok=True)
        (out_dir / "Microsoft-Rocketbox.txt").write_bytes(
            archive.read("Microsoft-Rocketbox.txt")
        )
    return EXTRACT


def textured(api, name, path, rough=0.8):
    mat = api.material(name, (1, 1, 1), rough=rough)
    image = bpy.data.images.load(str(path), check_existing=True)
    image.pack()
    node = mat.node_tree.nodes.new("ShaderNodeTexImage")
    node.image = image
    mat.node_tree.links.new(
        node.outputs["Color"],
        mat.node_tree.nodes.get("Principled BSDF").inputs["Base Color"],
    )
    return mat


def import_posed_body(api, role, loc, yaw, cloth, gear, hand_targets, lean_pitch=-0.04):
    """Import SK_USInfantry.glb, strip ruck, pose seated with custom hand targets, bake mesh."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(EXTRACT / "SK_USInfantry.glb"))
    added = set(bpy.data.objects) - before
    rig = next(o for o in added if o.type == "ARMATURE")
    body = next(
        o
        for o in added
        if o.type == "MESH"
        and any(m and m.name.startswith("Uniform") for m in o.data.materials)
    )
    ruck = body.vertex_groups["Ruck"].index
    remove = {
        v.index
        for v in body.data.vertices
        if any(g.group == ruck and g.weight > 0.5 for g in v.groups)
    }
    bm = bmesh.new()
    bm.from_mesh(body.data)
    bm.verts.ensure_lookup_table()
    bmesh.ops.delete(
        bm, geom=[v for v in bm.verts if v.index in remove], context="VERTS"
    )
    bm.to_mesh(body.data)
    bm.free()

    for i, mat in enumerate(body.data.materials):
        body.data.materials[i] = cloth if mat.name.startswith("Uniform") else gear

    lean = Quaternion((0, 1, 0), lean_pitch)

    def joint(name, location, rotation=None):
        bone = rig.data.bones[name]
        rotation = rotation or Quaternion((1, 0, 0), 0)
        rig.pose.bones[name].matrix = (
            Matrix.Translation(Vector(location))
            @ (rotation @ bone.matrix_local.to_quaternion()).to_matrix().to_4x4()
        )

    joint("Pelvis", (0, 0, 0))
    joint("Torso", (0, 0, 0), lean)
    joint("Ruck", (-0.22, 0, 0.33), lean)

    for suffix, side in (("L", 1), ("R", -1)):
        hip = Vector((0, side * 0.108, 0))
        knee = Vector((0.41, side * 0.115, -0.02))
        ankle = Vector((0.50, side * 0.115, -0.42))
        joint(
            "Thigh" + suffix,
            hip,
            Vector((0, 0, -1)).rotation_difference((knee - hip).normalized()),
        )
        joint(
            "Shin" + suffix,
            knee,
            Vector((0, 0, -1)).rotation_difference((ankle - knee).normalized()),
        )

        shoulder = lean @ Vector((0.03, side * 0.215, 0.40))
        elbow_hint, hand_pos = hand_targets[suffix]
        direction = (Vector(elbow_hint) - shoulder).normalized()
        elbow = shoulder + direction * 0.255
        joint(
            "Arm" + suffix,
            shoulder,
            Vector((0, 0, -1)).rotation_difference(direction),
        )
        joint(
            "Fore" + suffix,
            elbow,
            Vector((0, 0, -1)).rotation_difference((Vector(hand_pos) - elbow).normalized()),
        )

    bpy.context.view_layer.update()
    deps = bpy.context.evaluated_depsgraph_get()
    data = bpy.data.meshes.new_from_object(
        body.evaluated_get(deps), preserve_all_data_layers=True, depsgraph=deps
    )
    obj = bpy.data.objects.new(f"Crew {role} US infantry body", data)
    bpy.context.scene.collection.objects.link(obj)
    obj.location = loc
    obj.rotation_euler = Euler((0.0, 0.0, yaw), "XYZ")
    obj["source_asset"] = "Tools/RiverfrontUSInfantryArt.zip:SK_USInfantry.glb"
    for old in added:
        bpy.data.objects.remove(old, do_unlink=True)
    api.PARTS.append(obj)
    return lean


def import_face(api, role, face_id, head_world, yaw, lean, mat):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(EXTRACT / f"SM_USHead{face_id}.glb"))
    added = set(bpy.data.objects) - before
    obj = next(
        o
        for o in added
        if o.type == "MESH"
        and any(m and m.name.startswith("Face") for m in o.data.materials)
    )
    face_indices = {
        i for i, m in enumerate(obj.data.materials) if m.name.startswith("Face")
    }
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.delete(
        bm, geom=[f for f in bm.faces if f.material_index not in face_indices], context="FACES"
    )
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.materials.clear()
    obj.data.materials.append(mat)
    for polygon in obj.data.polygons:
        polygon.material_index = 0
    obj.parent = None
    obj.name = f"Crew {role} US infantry face"
    obj.location = head_world
    rot = Quaternion((0, 0, 1), yaw) @ lean
    obj.rotation_euler = rot.to_euler()
    obj["source_asset"] = (
        f"Tools/RiverfrontUSInfantryArt.zip:SM_USHead{face_id}.glb / Face primitive"
    )
    for other in added:
        if other != obj:
            bpy.data.objects.remove(other, do_unlink=True)
    api.PARTS.append(obj)


def flight_helmet(api, role, head_world, yaw, olive, dark):
    """Build an HGU-56/P-style Army aviation helmet rotated by yaw around Z."""
    rot_m = Matrix.Rotation(yaw, 3, "Z")
    origin = Vector(head_world)

    def pt(lx, ly, lz):
        v = origin + rot_m @ Vector((lx, ly, lz))
        return (v.x, v.y, v.z)

    profile = [
        (0.025, -0.012, 0.117, 0.115),
        (0.075, -0.010, 0.139, 0.130),
        (0.145, -0.015, 0.137, 0.128),
        (0.205, -0.022, 0.112, 0.106),
        (0.250, -0.025, 0.061, 0.065),
        (0.270, -0.025, 0.002, 0.002),
    ]
    sides = 28
    vertices = [
        pt(cx + rx * math.cos(i * math.tau / sides), ry * math.sin(i * math.tau / sides), zz)
        for zz, cx, rx, ry in profile
        for i in range(sides)
    ]
    faces = []
    for j in range(len(profile) - 1):
        for i in range(sides):
            a = (i + 0.5) * math.tau / sides
            if math.cos(a) > 0.48 and (profile[j][0] + profile[j + 1][0]) * 0.5 < 0.14:
                continue
            faces.append(
                (
                    j * sides + i,
                    j * sides + (i + 1) % sides,
                    (j + 1) * sides + (i + 1) % sides,
                    (j + 1) * sides + i,
                )
            )
    obj = api.mesh(f"Crew {role} flight helmet", vertices, faces, olive)
    for polygon in obj.data.polygons:
        polygon.use_smooth = True
    mod = obj.modifiers.new("Flight helmet shell thickness", "SOLIDIFY")
    mod.thickness = 0.004

    visor_h = api.box(f"Crew {role} raised visor housing", pt(0.105, 0, 0.175), (0.065, 0.218, 0.068), olive, 0.022)
    visor_h.rotation_euler.z = yaw
    visor_e = api.box(f"Crew {role} raised visor edge", pt(0.140, 0, 0.160), (0.012, 0.202, 0.026), dark, 0.010)
    visor_e.rotation_euler.z = yaw
    for side in (-1, 1):
        ear = api.uv(f"Crew {role} helmet ear shell", pt(-0.017, side * 0.128, 0.067), (0.055, 0.025, 0.075), olive)
        ear.rotation_euler.z = yaw
        seal = api.uv(f"Crew {role} helmet ear seal", pt(-0.017, side * 0.111, 0.052), (0.048, 0.014, 0.061), dark)
        seal.rotation_euler.z = yaw
    api.line(
        f"Crew {role} flight microphone",
        [pt(-0.025, -0.145, 0.05), pt(0.070, -0.138, -0.005), pt(0.138, -0.078, -0.027)],
        0.006,
        dark,
    )
    api.uv(f"Crew {role} microphone capsule", pt(0.138, -0.078, -0.027), (0.013, 0.010, 0.010), dark)
    return obj


def build_blackhawk_crew(api, dark, steel):
    """Build 2 cockpit pilots (side-by-side) and 2 M134 door gunners (port & starboard)."""
    source = inputs()
    cloth_sgt = textured(api, "Crew US infantry uniform SGT", source / "T_Uniform_SGT.png")
    cloth_spc = textured(api, "Crew US infantry uniform SPC", source / "T_Uniform_SPC.png")
    gear = api.material("Crew US infantry equipment", (0.15, 0.16, 0.12), rough=0.8)
    node = gear.node_tree.nodes.new("ShaderNodeVertexColor")
    node.layer_name = "Color"
    gear.node_tree.links.new(
        node.outputs["Color"], gear.node_tree.nodes.get("Principled BSDF").inputs["Base Color"]
    )
    gear.node_tree.links.new(
        node.outputs["Alpha"], gear.node_tree.nodes.get("Principled BSDF").inputs["Roughness"]
    )
    helmet_mat = api.material("Crew flight helmet finish", (0.11, 0.13, 0.09), 0.15, 0.56)
    belt_mat = api.material("Crew flight harness", (0.20, 0.21, 0.14), rough=0.88)
    cushion_mat = api.material("Crew armored seat", (0.035, 0.042, 0.036), rough=0.84)

    # 1) Pilots: side-by-side in armored cockpit seats (+X forward, +Y port, -Y starboard)
    pilot_hands = {
        "L": ((0.18, 0.28, 0.12), (0.38, 0.24, 0.08)),   # collective lever
        "R": ((0.22, -0.22, 0.15), (0.48, -0.05, 0.20)), # cyclic stick
    }
    for role, face_id, y_pos, cloth in (
        ("starboard pilot", "01", -0.48, cloth_sgt),
        ("port copilot", "03", 0.48, cloth_sgt),
    ):
        hip = Vector((3.48, y_pos, 1.18))
        lean = import_posed_body(api, role, hip, 0.0, cloth, gear, pilot_hands, lean_pitch=-0.04)
        head = hip + lean @ Vector((0.018, 0.0, 0.57))
        face = textured(api, f"Crew US infantry face {face_id}", source / f"T_Face{face_id}.png", 0.72)
        import_face(api, role, face_id, head, 0.0, lean, face)
        flight_helmet(api, role, head, 0.0, helmet_mat, dark)

        # Armored pilot seat bucket, backrest, headrest, cyclic & collective
        api.box(f"Crew {role} seat cushion", (hip.x - 0.02, y_pos, hip.z - 0.17), (0.48, 0.46, 0.10), cushion_mat, 0.03)
        api.box(f"Crew {role} seat back", (hip.x - 0.19, y_pos, hip.z + 0.18), (0.12, 0.46, 0.66), cushion_mat, 0.04)
        api.box(f"Crew {role} headrest", (hip.x - 0.20, y_pos, head.z + 0.05), (0.11, 0.24, 0.18), cushion_mat, 0.025)
        for side in (-1, 1):
            api.line(
                f"Crew {role} harness",
                [(hip.x + 0.08, y_pos + side * 0.11, hip.z + 0.45), (hip.x + 0.19, y_pos + side * 0.06, hip.z + 0.10)],
                0.015,
                belt_mat,
            )
        api.box(f"Crew {role} buckle", (hip.x + 0.20, y_pos, hip.z + 0.10), (0.02, 0.07, 0.04), steel, 0.004)
        # Cyclic stick
        api.line(
            f"Crew {role} cyclic",
            [(hip.x + 0.52, y_pos - 0.02, 0.80), (hip.x + 0.47, y_pos - 0.04, 1.38)],
            0.016,
            dark,
        )
        # Collective lever
        api.line(
            f"Crew {role} collective",
            [(hip.x + 0.10, y_pos + 0.25, 0.85), (hip.x + 0.40, y_pos + 0.24, 1.24)],
            0.018,
            dark,
        )

    # 2) Door gunners: seated in the forward gunner window stations facing outboard (+Y / -Y),
    # hands reaching directly onto the M134 spade grips!
    gunner_hands = {
        "L": ((0.18, 0.22, 0.22), (0.40, 0.10, 0.28)),
        "R": ((0.18, -0.22, 0.22), (0.40, -0.10, 0.28)),
    }
    for role, face_id, y_pos, yaw in (
        ("port door gunner", "05", 0.56, math.pi / 2),
        ("starboard door gunner", "08", -0.56, -math.pi / 2),
    ):
        hip = Vector((2.36, y_pos, 1.15))
        lean = import_posed_body(api, role, hip, yaw, cloth_spc, gear, gunner_hands, lean_pitch=0.06)
        rot_m = Matrix.Rotation(yaw, 3, "Z")
        head = hip + rot_m @ (lean @ Vector((0.018, 0.0, 0.57)))
        face = textured(api, f"Crew US infantry face {face_id}", source / f"T_Face{face_id}.png", 0.72)
        import_face(api, role, face_id, head, yaw, lean, face)
        flight_helmet(api, role, head, yaw, helmet_mat, dark)

        # Gunner seat facing outboard
        sign = 1.0 if y_pos > 0 else -1.0
        api.box(f"Crew {role} seat base", (hip.x, y_pos - sign * 0.04, hip.z - 0.17), (0.44, 0.44, 0.09), cushion_mat, 0.03)
        api.box(f"Crew {role} seat back", (hip.x, y_pos - sign * 0.21, hip.z + 0.16), (0.44, 0.10, 0.58), cushion_mat, 0.035)
        api.cylinder(
            f"Crew {role} seat frame L",
            (hip.x - 0.18, y_pos - sign * 0.20, 0.70),
            (hip.x - 0.18, y_pos - sign * 0.20, hip.z - 0.15),
            0.018,
            steel,
        )
        api.cylinder(
            f"Crew {role} seat frame R",
            (hip.x + 0.18, y_pos - sign * 0.20, 0.70),
            (hip.x + 0.18, y_pos - sign * 0.20, hip.z - 0.15),
            0.018,
            steel,
        )
        # Gunner retention strap
        api.line(
            f"Crew {role} gunner belt",
            [(hip.x, y_pos - sign * 0.25, 0.82), (hip.x, y_pos - sign * 0.12, hip.z + 0.10)],
            0.016,
            belt_mat,
        )
