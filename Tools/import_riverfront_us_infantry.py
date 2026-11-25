"""Import the approved US squad art from the adjacent authoring archive."""
from pathlib import Path
from zipfile import ZipFile
import unreal

DEST = "/Game/Riverfront/Infantry/US"
SOURCE = Path(unreal.Paths.project_intermediate_dir()).resolve() / "RiverfrontSources/USInfantry"
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
graph = unreal.MaterialEditingLibrary

def asset(name, cls, factory):
    path = DEST + "/" + name
    return assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(name, DEST, cls, factory)

def import_asset(path, cls):
    task = unreal.AssetImportTask()
    task.filename = str(path)
    task.destination_path = DEST
    task.automated = True
    task.replace_existing = True
    if path.suffix == ".glb":
        stack = unreal.InterchangePipelineStackOverride()
        pipeline = unreal.InterchangeGenericAssetsPipeline()
        pipeline.common_meshes_properties.recompute_normals = False
        pipeline.material_pipeline.import_materials = False
        pipeline.mesh_pipeline.create_physics_asset = False
        stack.override_pipelines = [unreal.SoftObjectPath(pipeline.get_path_name())]
        task.options = stack
    tools.import_asset_tasks([task])
    matches = [obj for obj in task.get_objects() if isinstance(obj, cls)]
    if len(matches) != 1:
        raise RuntimeError(f"{path}: expected one {cls}, got {task.get_objects()}")
    obj = matches[0]
    if obj.get_name() != path.stem and not assets.rename_loaded_asset(obj, DEST + "/" + path.stem):
        raise RuntimeError(f"Could not rename {obj}")
    return obj

# Restore exactly the authoring inputs used for this version of the roster.
SOURCE.mkdir(parents=True, exist_ok=True)
with ZipFile(Path(__file__).with_name("RiverfrontUSInfantryArt.zip")) as archive:
    for name in archive.namelist():
        if Path(name).name == name and Path(name).suffix in {".glb", ".png"}:
            (SOURCE / name).write_bytes(archive.read(name))

textures = {p.stem: import_asset(p, unreal.Texture2D) for p in sorted(SOURCE.glob("T_*.png"))}
if len(textures) != 16:
    raise RuntimeError("Expected eleven face maps, four uniform maps and the helmet cover")

def material(name):
    mat = asset(name, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_skeletal_mesh", True)
    mat.set_editor_property("used_with_nanite", True)
    graph.delete_all_material_expressions(mat)
    return mat

base = material("M_USCloth")
tex = graph.create_material_expression(base, unreal.MaterialExpressionTextureSampleParameter2D)
tex.set_editor_property("parameter_name", "Albedo")
tex.set_editor_property("texture", textures["T_Uniform_PFC"])
graph.connect_material_property(tex, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
rough = graph.create_material_expression(base, unreal.MaterialExpressionConstant)
rough.set_editor_property("r", .86)
graph.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
graph.recompile_material(base)
gear = material("M_USGear")
vertex = graph.create_material_expression(gear, unreal.MaterialExpressionVertexColor)
graph.connect_material_property(vertex, "", unreal.MaterialProperty.MP_BASE_COLOR)
graph.connect_material_property(vertex, "A", unreal.MaterialProperty.MP_ROUGHNESS)
graph.recompile_material(gear)
materials = {}
for name, texture in textures.items():
    mi = asset("MI_" + name[2:], unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    graph.set_material_instance_parent(mi, base)
    graph.set_material_instance_texture_parameter_value(mi, "Albedo", texture)
    graph.update_material_instance(mi)
    materials[name[2:]] = mi
for path in sorted(SOURCE.glob("*.glb")):
    skinned = path.stem.startswith("SK_")
    mesh = import_asset(path, unreal.SkeletalMesh if skinned else unreal.StaticMesh)
    property_name = "materials" if skinned else "static_materials"
    slots = list(mesh.get_editor_property(property_name))
    expected = {"Uniform": materials["Uniform_PFC"], "Equipment": gear} if skinned else {
        "Face": materials["Face" + path.stem[-2:]], "Cover": materials["Helmet"], "Equipment": gear}
    mesh.modify()
    for index, slot in enumerate(slots):
        key = str(slot.get_editor_property("material_slot_name"))
        mat = expected[key]
        if skinned:
            slot.set_editor_property("material_interface", mat)
        else:
            mesh.set_material(index, mat)
    if skinned:
        mesh.set_editor_property(property_name, slots)
    actual = {str(slot.get_editor_property("material_slot_name")): slot.get_editor_property("material_interface")
              for slot in mesh.get_editor_property(property_name)}
    if actual != expected:
        raise RuntimeError(f"{path} has incorrect material bindings: {actual}")
    if skinned:
        skeleton = mesh.get_editor_property("skeleton")
        if not skeleton:
            raise RuntimeError("Missing US infantry skeleton")
        unreal.log(f"US_BODY skeleton={skeleton.get_path_name()} bounds={mesh.get_bounds()}")
    unreal.log("US_INFANTRY_IMPORTED " + mesh.get_path_name())
if not assets.save_directory(DEST, only_if_is_dirty=False, recursive=True):
    raise RuntimeError("Could not save US infantry assets")
