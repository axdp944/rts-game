"""Apply portable GLB paint factors through one shared Unreal PBR material.

Interchange retains old material graphs when an existing mesh is reimported.
Explicit instances make paint updates reproducible and share the shader.
"""
import json
from pathlib import Path
import re
import struct

import unreal

ROOT = Path(unreal.Paths.project_dir()).resolve()
DEST = "/Game/Riverfront/SupportUnits"
editor = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
library = unreal.MaterialEditingLibrary
paint_path = f"{DEST}/M_SupportPaint"
master = editor.load_asset(paint_path) if editor.does_asset_exist(paint_path) else None
if master is None:
    master = tools.create_asset("M_SupportPaint", DEST, unreal.Material, unreal.MaterialFactoryNew())
    tint = library.create_material_expression(master, unreal.MaterialExpressionVectorParameter, -300, 0)
    tint.set_editor_property("parameter_name", "BaseTint")
    library.connect_material_property(tint,"",unreal.MaterialProperty.MP_BASE_COLOR)
    for index, (name, prop) in enumerate((("Metallic",unreal.MaterialProperty.MP_METALLIC), ("Roughness",unreal.MaterialProperty.MP_ROUGHNESS)),1):
        node = library.create_material_expression(master, unreal.MaterialExpressionScalarParameter, -300, index*150)
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("default_value", .5)
        library.connect_material_property(node,"",prop)
    library.recompile_material(master)
master.set_editor_property("used_with_nanite", True)
library.recompile_material(master)

for path in sorted((ROOT / "SourceAssets/Riverfront/SupportUnits").glob("*.glb")):
    data = path.read_bytes()
    length = struct.unpack_from("<I",data,12)[0]
    gltf = json.loads(data[20:20+length])
    materials = {}
    for source in gltf.get("materials",[]):
        pbr = source.get("pbrMetallicRoughness",{})
        if "baseColorTexture" in pbr or "Wardrobe" in source.get("name",""):
            continue
        if source.get("alphaMode","OPAQUE") != "OPAQUE" or any(source.get("emissiveFactor",[0,0,0])):
            continue
        safe = re.sub(r"[^0-9A-Za-z_]", "_", source["name"])
        name = "MI_Runtime_" + safe
        asset_path = f"{DEST}/{name}"
        instance = editor.load_asset(asset_path) if editor.does_asset_exist(asset_path) else None
        if instance is None:
            instance = tools.create_asset(name, DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        library.set_material_instance_parent(instance, master)
        rgba = pbr.get("baseColorFactor",[1,1,1,1])
        metallic = pbr.get("metallicFactor",1)
        roughness = pbr.get("roughnessFactor",1)
        if source["name"] == "DShK blued steel":
            # A coated, worn finish needs broad diffuse response in the game
            # lighting, rather than disappearing into a dark metal reflection.
            rgba = [.050, .060, .058, 1]
            metallic = .42
            roughness = .54
        library.set_material_instance_vector_parameter_value(instance,"BaseTint",unreal.LinearColor(*rgba))
        library.set_material_instance_scalar_parameter_value(instance,"Metallic",metallic)
        library.set_material_instance_scalar_parameter_value(instance,"Roughness",roughness)
        materials[safe] = instance
    mesh = editor.load_asset(f"{DEST}/{path.stem}")
    key = "materials" if path.stem.startswith("SK_") else "static_materials"
    slots = list(mesh.get_editor_property(key))
    for index, slot in enumerate(slots):
        name = str(slot.get_editor_property("material_slot_name"))
        if "Wardrobe" in name:
            slot.set_editor_property("material_interface", editor.load_asset("/Game/Riverfront/Infantry/US/M_USGear"))
        elif name in materials:
            slot.set_editor_property("material_interface",materials[name])
        surface = slot.get_editor_property("material_interface")
        if key == "materials" and isinstance(surface, unreal.Material):
            surface.set_editor_property("used_with_skeletal_mesh", True)
            library.recompile_material(surface)
        slots[index] = slot
    mesh.set_editor_property(key,slots)
    if key == "static_materials":
        # These modest moving assemblies contain translucent canopy sections;
        # use the ordinary mesh renderer instead of Nanite's material fallback.
        settings = mesh.get_editor_property("nanite_settings")
        settings.enabled = False
        mesh.set_editor_property("nanite_settings", settings)
    editor.save_loaded_asset(mesh, only_if_is_dirty=False)
editor.save_directory(DEST,only_if_is_dirty=False,recursive=True)
unreal.log("SUPPORT_PAINT_REFRESH_COMPLETE")
