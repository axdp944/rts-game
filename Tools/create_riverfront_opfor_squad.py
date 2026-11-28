"""Build and review the six-person Riverfront OPFOR squad in Blender."""
import math
from pathlib import Path

import bpy
from mathutils import Matrix, Quaternion, Vector

import riverfront_art_geometry as art
import dshk_taliban_crew as infantry
from riverfront_opfor_props import Equipment, materials, wood_uv

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "SourceAssets/Riverfront/TalibanInfantry/Squad"
INPUTS = ROOT / "Intermediate/RiverfrontOpforSquad/Outfits"
REVIEW = ROOT / "ReferenceArchive/Riverfront/Taliban-infantry/reviews/squad-01"

# Asset-local +X is forward. Anchors put the two hands on the visible prop surfaces.
PROPS = {
    "AK47": ("ak", (-.127,0,-.088), (.184,.003,-.037)),
    "PKM": ("pkm", (-.105,0,-.104), (.171,.004,-.060)),
    "SVD": ("svd", (-.131,0,-.062), (.197,.002,-.036)),
    "RPG": ("rpg", (.194,0,-.065), (.046,0,-.062)),
    "RPGPack": ("pack", None, None),
}
# Lightly varied feet, muzzle pitch and head direction for the review formation.
SOLDIERS = (
    ("01_Rifleman", "turban", "AK47", -18, -16, 3),
    ("02_Rifleman", "scarf", "AK47", -5, -35, -16),
    ("03_Rifleman", "turban", "AK47", 9, -12, -15),
    ("04_MachineGunner", "pakol", "PKM", -17, -18, 12),
    ("05_Marksman", "pakol", "SVD", -8, -23, 10),
    ("06_Launcher", "scarf", "RPG", -12, 15, -2),
)


def group(name, parent=None):
    obj = bpy.data.objects.new(name, None)
    bpy.context.collection.objects.link(obj)
    obj.parent = parent
    return obj


def build_equipment(kind, equipment):
    root = group(kind)
    start = len(art.PARTS)
    getattr(equipment, PROPS[kind][0])()
    objects = art.PARTS[start:]
    wood_uv(objects, equipment.palette)
    for obj in objects:
        obj.parent = root
    root["visual_prop"] = kind
    return root, objects


def export_glb(path, objects):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.ops.export_scene.gltf(filepath=str(path), export_format="GLB", use_selection=True,
                              export_animations=False, export_all_vertex_colors=True, export_normals=True)


def instance_equipment(kind, masters, parent):
    root = group(kind, parent)
    for master in masters[kind][1]:
        child = master.copy()
        bpy.context.collection.objects.link(child)
        child.parent = root
    return root


def figure(index, spec, masters):
    tag, outfit, kind, yaw_deg, pitch, gaze = spec
    root = group(tag)
    root["equipment"] = kind
    character = infantry.create(tag, tag, root, inputs=INPUTS, wardrobe=outfit, close_hands=True)
    if kind == "RPG":
        character["body"]["loadout"] = "RPG and three decorative spare rounds"

    weapon = instance_equipment(kind, masters, root)
    hip = Vector((0, 0, .974 + (.010, -.008, .016, -.014, .005, 0)[index]))
    tilt = math.radians((1., 3., -1., 3., 2., -3.)[index])
    torso_rotation = Quaternion((0,1,0), tilt)
    _, trigger, support = PROPS[kind]
    if kind == "RPG":
        prop_position = (.058,-.105,1.442)
        weapon.rotation_euler = (0, math.radians(-pitch), math.radians(28))
    else:
        prop_position = (.285,-.045,1.362 + (0,.014,-.013,.015,.015,0)[index])
        weapon.rotation_euler = (0, math.radians(-pitch), math.radians(50 - 2*(index%3)))
    weapon.location = prop_position
    pose = Matrix.Translation(weapon.location) @ weapon.rotation_euler.to_matrix().to_4x4()
    grips = {"Left": pose @ Vector(support), "Right": pose @ Vector(trigger)}
    hand_direction = (weapon.rotation_euler.to_matrix() @ Vector((1, 0, 0)))
    approaches = {"Left": hand_direction + Vector((.12,.20,.32)),
                  "Right": hand_direction + Vector((.45,-.48,.04))}
    if kind == "RPG":
        approaches = {"Left":Vector((.50,-.6,.38)), "Right":Vector((.70,.27,.24))}
        pack = instance_equipment("RPGPack", masters, root)
        pack.rotation_mode = "QUATERNION"
        pack.rotation_quaternion = torso_rotation
        pack.location = hip + torso_rotation @ Vector((-.183,0,.355))
    stance = ((.065,.135),(-.053,-.122)) if index%2 else ((-.070,.138),(.111,-.119))
    feet = infantry.feet_for(character, (0,0,0), 0, stance)
    infantry.pose(character, hip, torso_rotation, feet, 0, grips,
                  approaches=approaches, head_angles=(math.radians(gaze), .03))
    root.rotation_euler.z = math.radians(yaw_deg)
    # The camera is on +X and sees +Y to the right.
    root.location = ((.09,-.04,.07,-.05,.06,-.02)[index], (index-2.5)*.87, 0)
    return root


def light(name, location, target, power, size, color):
    data = bpy.data.lights.new(name, "AREA")
    data.energy, data.shape, data.size, data.color = power, "DISK", size, color
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    obj.location = location
    obj.rotation_euler = (Vector(target)-obj.location).to_track_quat("-Z","Y").to_euler()


def camera(name, location, target, scale):
    data = bpy.data.cameras.new(name)
    data.type, data.ortho_scale = "ORTHO", scale
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    obj.location = location
    obj.rotation_euler = (Vector(target)-obj.location).to_track_quat("-Z","Y").to_euler()
    return obj


def render(scene, viewpoint, filename, width, height):
    scene.camera = viewpoint
    scene.render.resolution_x, scene.render.resolution_y = width, height
    scene.render.filepath = str(REVIEW / filename)
    bpy.ops.render.render(write_still=True)


def main():
    SOURCE.mkdir(parents=True, exist_ok=True)
    REVIEW.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    palette = materials()
    equipment = Equipment(palette)
    masters = {kind: build_equipment(kind,equipment) for kind in PROPS}
    for kind,(root, objects) in masters.items():
        export_glb(SOURCE/f"SM_OPFOR_{kind}.glb", [root, *objects])
    squad = [figure(index, spec, masters) for index,spec in enumerate(SOLDIERS)]
    export_glb(SOURCE/"RiverfrontOPFOR_SquadReview.glb", [obj for root in squad for obj in (root,*root.children_recursive)])

    # Keep the reusable prop objects accessible in the .blend but out of squad shots.
    master_collection = bpy.data.collections.new("Equipment library")
    bpy.context.scene.collection.children.link(master_collection)
    for root, objects in masters.values():
        for obj in (root,*objects):
            for collection in list(obj.users_collection):
                collection.objects.unlink(obj)
            master_collection.objects.link(obj)
    master_collection.hide_render = True
    master_collection.hide_viewport = True

    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 28
    scene.cycles.use_denoising = True
    scene.world = bpy.data.worlds.new("Slate studio")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (.19,.22,.27,1)
    scene.world.node_tree.nodes["Background"].inputs[1].default_value = .29
    scene.view_settings.view_transform = "AgX"
    ground = art.material("Warm slate backdrop", (.152,.151,.143), rough=.89)
    art.box("Studio floor", (0,0,-.050), (200,200,.070), ground, 0)
    light("Large warm key", (4,-3,6), (0,-.7,.8), 1420, 5.0, (1,.87,.74))
    light("Cool broad fill", (3,4,3.7), (0,1.2,.9), 740, 4.2, (.75,.85,1))
    light("Soft edge light", (-4,.5,5), (0,0,1), 1560, 4.9, (1,.94,.78))
    front = camera("Squad lineup", (8.65,.04,2.45), (0,0,.94), 5.56)
    pack_target = squad[-1].location + Vector((-.03,0,1.26))
    rear = camera("RPG carrier rear three-quarter", pack_target + Vector((-4,-2.1,1.05)), pack_target, 1.28)
    scene.camera = front
    scene.render.resolution_x, scene.render.resolution_y = 2200, 1050
    bpy.ops.wm.save_as_mainfile(filepath=str(SOURCE/"RiverfrontOPFOR_Squad.blend"))
    render(scene, front, "squad-lineup.png", 2200, 1050)
    render(scene, rear, "rpg-carrier-detail.png", 1150, 1320)

    for root in squad:
        for obj in root.children_recursive:
            obj.hide_render = True
    master_collection.hide_render = False
    master_collection.hide_viewport = False
    masters["RPGPack"][0].hide_render = True
    for obj in masters["RPGPack"][1]:
        obj.hide_render = True
    for kind, y_offset, z in (("AK47",-.04,2.00),("PKM",.01,1.57),("SVD",.04,1.18),("RPG",.066,.80)):
        root = masters[kind][0]
        root.location = (-.10,y_offset,z)
        root.rotation_euler = (math.radians(8),math.radians(-3),0)
    prop_camera = camera("Equipment profiles", (1.46,5.5,2.29), (0,0,1.40), 1.71)
    render(scene, prop_camera, "equipment-profiles.png", 1550, 1530)


if __name__ == "__main__":
    main()
