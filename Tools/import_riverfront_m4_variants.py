"""Import Riverfront's decorative carbine variants and their shared finish."""
from pathlib import Path

import unreal

folder = "/Game/Riverfront/Infantry/Carbines"
source = Path(unreal.Paths.project_intermediate_dir()).resolve() / "RiverfrontSources" / "Infantry"
editor = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
graph = unreal.MaterialEditingLibrary
path = folder + "/M_CarbineFinish"
material = editor.load_asset(path) if editor.does_asset_exist(path) else tools.create_asset(
    "M_CarbineFinish", folder, unreal.Material, unreal.MaterialFactoryNew()
)
graph.delete_all_material_expressions(material)

color = graph.create_material_expression(material, unreal.MaterialExpressionVertexColor, -600, 0)
position = graph.create_material_expression(material, unreal.MaterialExpressionLocalPosition, -600, 195)
finish = graph.create_material_expression(material, unreal.MaterialExpressionCustom, -370, 0)
pins = []
for name in ("Tint", "Finish", "Position"):
    pin = unreal.CustomInput()
    pin.set_editor_property("input_name", name)
    pins.append(pin)
finish.set_editor_property("inputs", pins)
finish.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
finish.set_editor_property("description", "Mottled coatings and fine finish variation")
finish.set_editor_property("code", """
float3 cell = floor(Position * 2.7);
float fleck = frac(sin(dot(cell, float3(12.9898, 78.233, 37.719))) * 43758.5453);
float mottling = sin(Position.x * .73 + sin(Position.y * 1.45)) * sin(Position.z * .91);
float lens = 1.0 - smoothstep(.20, .29, Finish);
float coating = .92 + .09 * mottling + .13 * fleck;
float edgeWear = (1.0 - smoothstep(.38, .48, Finish)) * (1.0 - lens);
float3 base = Tint.rgb * lerp(coating, 1.0, lens) + edgeWear * smoothstep(.91, 1.0, fleck) * .012;
return float4(base, saturate(Finish + (fleck - .5) * .08 * (1.0 - lens)));
""")
metal = graph.create_material_expression(material, unreal.MaterialExpressionCustom, -350, 260)
metal_input = unreal.CustomInput()
metal_input.set_editor_property("input_name", "Finish")
metal.set_editor_property("inputs", [metal_input])
metal.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
metal.set_editor_property("code", "return smoothstep(.23, .36, Finish) * (1.0 - smoothstep(.51, .64, Finish)) * .40;")
connections = (
    graph.connect_material_expressions(color, "", finish, "Tint"),
    graph.connect_material_expressions(color, "A", finish, "Finish"),
    graph.connect_material_expressions(position, "", finish, "Position"),
    graph.connect_material_expressions(color, "A", metal, "Finish"),

    graph.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC),
)
roughness = graph.create_material_expression(material, unreal.MaterialExpressionComponentMask, -120, 160)
roughness.set_editor_property("a", True)
base_color = graph.create_material_expression(material, unreal.MaterialExpressionComponentMask, -120, -40)
for channel in ("r", "g", "b"):
    base_color.set_editor_property(channel, True)
if not all((*connections, graph.connect_material_expressions(finish, "", base_color, ""),
            graph.connect_material_property(base_color, "", unreal.MaterialProperty.MP_BASE_COLOR), graph.connect_material_expressions(finish, "", roughness, ""),
            graph.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS))):
    raise RuntimeError("Could not connect carbine material")
graph.set_base_material_usage(material, unreal.MaterialUsage.MATUSAGE_NANITE)
graph.recompile_material(material)
if not editor.save_loaded_asset(material, False):
    raise RuntimeError("Carbine finish failed to save")

for config in ("ACOG", "Holo", "RedDot", "Iron"):
    name = "SM_USM4_" + config
    source_file = source / (name + ".glb")
    if not source_file.is_file():
        raise FileNotFoundError(source_file)
    task = unreal.AssetImportTask()
    task.filename = str(source_file)
    task.destination_path = folder
    task.automated = True
    task.replace_existing = True
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    pipeline.common_meshes_properties.recompute_normals = False
    pipeline.common_meshes_properties.recompute_tangents = False
    pipeline.material_pipeline.import_materials = False
    stack = unreal.InterchangePipelineStackOverride()
    stack.override_pipelines = [unreal.SoftObjectPath(pipeline.get_path_name())]
    task.options = stack
    tools.import_asset_tasks([task])
    meshes = [obj for obj in task.get_objects() if isinstance(obj, unreal.StaticMesh)]
    if len(meshes) != 1:
        raise RuntimeError(f"Expected one mesh from {source_file}")
    mesh = meshes[0]
    if mesh.get_name() != name and not editor.rename_loaded_asset(mesh, folder + "/" + name):
        raise RuntimeError(f"Could not name {name}")
    mesh.set_material(0, material)
    if not editor.save_loaded_asset(mesh, False):
        raise RuntimeError(f"Could not save {name}")
    unreal.log("RIVERFRONT_CARBINE_IMPORTED " + mesh.get_path_name())
