"""Add wrist and two-link digit chains to the archived US mesh. Run with Unreal PythonScript."""
import json
import struct
from pathlib import Path
from zipfile import ZipFile

NAME = "SK_USInfantryHands"
DEST = "/Game/Riverfront/Infantry/US"
DIGITS = ("Index", "Middle", "Ring", "Little", "Thumb")


def ramp(value, start, end):
    t = max(0., min(1., (value - start) / (end - start)))
    return t*t*(3 - 2*t)


def build(path):
    with ZipFile(Path(__file__).with_name("RiverfrontUSInfantryArt.zip")) as archive:
        src = archive.read("SK_USInfantry.glb")
    size, = struct.unpack_from("<I", src, 12)
    model = json.loads(src[20:20+size])
    buf = bytearray(src[28+size:])
    nodes = model["nodes"]
    nodes[0]["name"] = NAME
    skin = model["skins"][0]
    joints = skin["joints"]
    attrs = model["meshes"][0]["primitives"][0]["attributes"]

    def view(i):
        return model["bufferViews"][model["accessors"][i]["bufferView"]]

    matrices = model["accessors"][skin["inverseBindMatrices"]]
    block = view(skin["inverseBindMatrices"])
    assert block["byteOffset"] + block["byteLength"] == len(buf)

    def bone(name, parent, origin, pos):
        idx = len(nodes)
        nodes[parent].setdefault("children", []).append(idx)
        nodes.append(dict(name=name, translation=[a-b for a, b in zip(pos, origin)]))
        joints.append(idx)
        buf.extend(struct.pack("<16f", 1,0,0,0, 0,1,0,0, 0,0,1,0, *(-v for v in pos),1))
        matrices["count"] += 1
        block["byteLength"] += 64
        return len(joints)-1

    # GLB is Y-up in metres. Coordinates below are measured on the original
    # mirrored hands, in centimetres relative to the forearm axis.
    for side, sign in (("L", -1), ("R", 1)):
        fore = next(i for i, node in enumerate(nodes) if node["name"] == "Fore"+side)
        wrist = (.03, .833, sign*.215)
        palm = bone("Palm"+side, fore, nodes[fore]["translation"], wrist)
        fingers = []
        for digit, x, y, depth, length in zip(DIGITS, (2.7,-.35,-3,-4.7,2.5),
                (75.5,75.8,76.8,78,80), (.5,.6,.7,1,2.7), (3.8,3.7,3.1,2.1,2.6)):
            root = ((3+x)/100, y/100, sign*(21.5-depth)/100)
            tip = (root[0], root[1]-length/100, root[2]-sign*.006)
            if digit == "Thumb":
                tip = (.06, .775, sign*.165)
            base = bone(digit+side, joints[palm], wrist, root)
            end = bone(digit+"Tip"+side, joints[base], root, tip)
            fingers.append((base, end, y, length))

        offset = lambda name: view(attrs[name])["byteOffset"]
        counts = [0]*11
        for i in range(model["accessors"][attrs["POSITION"]]["count"]):
            ji, wi = offset("JOINTS_0")+4*i, offset("WEIGHTS_0")+16*i
            if buf[ji] != joints.index(fore):
                continue
            x, y, z = (100*v for v in struct.unpack_from("<3f", buf, offset("POSITION")+12*i))
            if y >= 85:
                continue
            depth = 21.5-sign*z
            thumb = x > 3.4 and depth > 3.1 and y > 74.9
            digit = 4 if thumb else (0 if x > 4.15 else 1 if x > 1.3 else 2 if x > -.98 else 3)
            base, end, start, length = fingers[digit]
            t = (depth-2.8 if thumb else start-y)
            hand = ramp(85-y, 0, 3.2)
            knuckle = ramp(t, -1.0, 1.0)
            distal = ramp(t, length-.85, length+.85)
            weights = (1-hand, hand*(1-knuckle), hand*knuckle*(1-distal), hand*knuckle*distal)
            ids = (joints.index(fore), palm, base, end)
            for b, w in zip(ids[1:], weights[1:]):
                counts[b-palm] += int(w > .5)
            struct.pack_into("<4B", buf, ji, *ids)
            struct.pack_into("<4f", buf, wi, *weights)
        assert min(counts) > 0, counts

    model["buffers"][0]["byteLength"] = len(buf)
    meta = json.dumps(model, separators=(",", ":")).encode()
    meta += b" " * (-len(meta)%4)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(struct.pack("<4sIII4s", b"glTF", 2, 28+len(meta)+len(buf), len(meta), b"JSON")
                     + meta + struct.pack("<I4s", len(buf), b"BIN\0") + buf)


def run():
    import unreal
    path = Path(unreal.Paths.project_intermediate_dir()).resolve() / "HandRig" / (NAME+".glb")
    build(path)
    task = unreal.AssetImportTask()
    task.filename, task.destination_path = str(path), DEST
    task.automated = task.replace_existing = True
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    pipeline.common_meshes_properties.recompute_normals = False
    pipeline.material_pipeline.import_materials = False
    pipeline.mesh_pipeline.create_physics_asset = False
    stack = unreal.InterchangePipelineStackOverride()
    stack.override_pipelines = [unreal.SoftObjectPath(pipeline.get_path_name())]
    task.options = stack
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh, = [a for a in task.get_objects() if isinstance(a, unreal.SkeletalMesh)]
    assets = unreal.EditorAssetLibrary
    assert mesh.get_name() == NAME, mesh.get_name()
    slots = list(mesh.get_editor_property("materials"))
    for slot in slots:
        material = {"Uniform":"MI_Uniform_PFC", "Equipment":"M_USGear"}[str(slot.get_editor_property("material_slot_name"))]
        slot.set_editor_property("material_interface", assets.load_asset(DEST+"/"+material))
    mesh.set_editor_property("materials", slots)
    skeleton = mesh.get_editor_property("skeleton")
    if not assets.save_loaded_assets([skeleton, mesh], only_if_is_dirty=False):
        raise RuntimeError("Could not save articulated infantry")
    unreal.log("HAND_RIG_SAVED "+mesh.get_path_name()+" "+skeleton.get_path_name())


if __name__ == "__main__":
    run()
