"""Import the pivot-aligned infantry meshes and their shared paint material."""

from pathlib import Path

import unreal


MESHES = "/Game/Riverfront/Infantry"
MATERIALS = "/Game/Riverfront/Materials"
SOURCES = Path(unreal.Paths.project_intermediate_dir()).resolve() / "RiverfrontSources/Infantry"
EDITOR = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
GRAPH = unreal.MaterialEditingLibrary


def asset(name, folder, kind, factory):
    path = f"{folder}/{name}"
    if EDITOR.does_asset_exist(path):
        return EDITOR.load_asset(path)
    return TOOLS.create_asset(name, folder, kind, factory)


surface = asset("M_InfantryPaint", MATERIALS, unreal.Material, unreal.MaterialFactoryNew())
GRAPH.delete_all_material_expressions(surface)
vertex = GRAPH.create_material_expression(surface, unreal.MaterialExpressionVertexColor, -590, 0)
tint = GRAPH.create_material_expression(surface, unreal.MaterialExpressionVectorParameter, -590, 165)
tint.set_editor_property("parameter_name", "UniformTint")
tint.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
product = GRAPH.create_material_expression(surface, unreal.MaterialExpressionMultiply, -260, 0)
connections = (
    GRAPH.connect_material_expressions(vertex, "", product, "A"),
    GRAPH.connect_material_expressions(tint, "RGB", product, "B"),
    GRAPH.connect_material_property(product, "", unreal.MaterialProperty.MP_BASE_COLOR),
    GRAPH.connect_material_property(vertex, "A", unreal.MaterialProperty.MP_ROUGHNESS),
)
if not all(connections):
    raise RuntimeError("Could not connect the infantry material inputs")
GRAPH.recompile_material(surface)
EDITOR.save_loaded_asset(surface, False)

opfor = asset("MI_InfantryOpfor", MATERIALS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
GRAPH.set_material_instance_parent(opfor, surface)
GRAPH.set_material_instance_vector_parameter_value(opfor, "UniformTint", unreal.LinearColor(0.71, 0.84, 1.13, 1.0))
GRAPH.update_material_instance(opfor)
EDITOR.save_loaded_asset(opfor, False)

for role in ("Torso", "Head", "Pack", "Sleeve", "Forearm", "Pelvis", "Thigh", "Shin", "M4A1", "M249", "M16A1_M203"):
    name = f"SM_{role}"
    path = SOURCES / f"{name}.glb"
    if not path.is_file():
        raise FileNotFoundError(path)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(path))
    task.set_editor_property("destination_path", MESHES)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    TOOLS.import_asset_tasks([task])
    meshes = [item for item in task.get_objects() if isinstance(item, unreal.StaticMesh)]
    if len(meshes) != 1:
        raise RuntimeError(f"Expected one static mesh from {name}, found {len(meshes)}")
    mesh = meshes[0]
    package = f"{MESHES}/{name}"
    if mesh.get_path_name().split(".")[0] != package and not EDITOR.rename_loaded_asset(mesh, package):
        raise RuntimeError(f"Could not set package name for {name}")
    mesh.set_material(0, surface)
    if not EDITOR.save_loaded_asset(mesh, False):
        raise RuntimeError(f"Could not save {name}")
    unreal.log(f"RIVERFRONT_INFANTRY_MESH {name} bounds={mesh.get_bounding_box()}")
