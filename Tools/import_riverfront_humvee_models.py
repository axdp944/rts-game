"""Import the Humvee meshes and build vehicle finish and glazing materials."""

from pathlib import Path

import unreal

destination = "/Game/Riverfront/Humvee"
sources = Path(unreal.Paths.project_intermediate_dir()).resolve() / "RiverfrontSources/Humvee"
editor = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
graph = unreal.MaterialEditingLibrary
prop = unreal.MaterialProperty


def material(name):
    path = f"{destination}/{name}"
    mat = (
        editor.load_asset(path)
        if editor.does_asset_exist(path)
        else tools.create_asset(name, destination, unreal.Material, unreal.MaterialFactoryNew())
    )
    graph.delete_all_material_expressions(mat)
    return mat


def node(mat, kind, x, y, **settings):
    expression = graph.create_material_expression(mat, kind, x, y)
    for key, value in settings.items():
        expression.set_editor_property(key, value)
    return expression


def wire(src, pin, dst, slot):
    if not graph.connect_material_expressions(src, pin, dst, slot):
        raise RuntimeError(f"Could not connect {src} to {slot}")


def output(src, slot, pin=""):
    if not graph.connect_material_property(src, pin, slot):
        raise RuntimeError(f"Could not connect material output {slot}")


def save(mat):
    graph.recompile_material(mat)
    if not editor.save_loaded_asset(mat, False):
        raise RuntimeError(f"Could not save {mat}")


def texture(name):
    task = unreal.AssetImportTask()
    task.filename = str(sources / f"{name}.png")
    task.destination_path = destination
    task.automated = True
    task.replace_existing = True
    tools.import_asset_tasks([task])
    tex = editor.load_asset(f"{destination}/{name}")
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    editor.save_loaded_asset(tex, False)
    return tex


surface = material("M_HumveeFinish")
wear = texture("T_HumveeWear")
marks = texture("T_HumveeMarkings")
inputs = (
    ("Position", node(surface, unreal.MaterialExpressionLocalPosition, -680, -300), ""),
    ("Tint", node(surface, unreal.MaterialExpressionVertexColor, -680, -140), ""),
    (
        "Wear",
        node(
            surface,
            unreal.MaterialExpressionTextureObject,
            -680,
            40,
            texture=wear,
            sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS,
        ),
        "",
    ),
    (
        "Marks",
        node(
            surface,
            unreal.MaterialExpressionTextureObject,
            -680,
            240,
            texture=marks,
            sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS,
        ),
        "",
    ),
)
inputs += (("Finish", inputs[1][1], "A"),)
code = (Path(unreal.Paths.project_dir()).resolve() / "Tools/RiverfrontHumveeFinish.hlsl").read_text()
pins = []
for key, _, _ in inputs:
    pin = unreal.CustomInput()
    pin.set_editor_property("input_name", key)
    pins.append(pin)
finish = node(
    surface,
    unreal.MaterialExpressionCustom,
    -340,
    -100,
    description="Weathered vehicle surfaces",
    output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT4,
    inputs=pins,
    code=code,
)
for key, expr, pin in inputs:
    wire(expr, pin, finish, key)
rgb = node(surface, unreal.MaterialExpressionComponentMask, -120, -120, r=True, g=True, b=True)
alpha = node(surface, unreal.MaterialExpressionComponentMask, -120, 40, a=True)
wire(finish, "", rgb, "")
wire(finish, "", alpha, "")
output(rgb, prop.MP_BASE_COLOR)
output(alpha, prop.MP_ROUGHNESS)
graph.set_base_material_usage(surface, unreal.MaterialUsage.MATUSAGE_NANITE)
save(surface)

glass = material("M_HumveeGlass")
glass.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
glass.set_editor_property("two_sided", True)
glass.set_editor_property(
    "translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING
)
tint = node(
    glass,
    unreal.MaterialExpressionConstant3Vector,
    -430,
    -200,
    constant=unreal.LinearColor(0.076, 0.140, 0.147, 1),
)
output(tint, prop.MP_BASE_COLOR)
output(node(glass, unreal.MaterialExpressionConstant, -260, -50, r=0.14), prop.MP_ROUGHNESS)
output(node(glass, unreal.MaterialExpressionConstant, -260, 40, r=0.69), prop.MP_SPECULAR)
fresnel = node(glass, unreal.MaterialExpressionFresnel, -460, 220, exponent=3.2, base_reflect_fraction=0.60)
output(fresnel, prop.MP_OPACITY)
save(glass)

for part in ("Hull", "Glass", "Wheel", "Cupola", "CupolaGlass", "MK19"):
    name = f"SM_Humvee{part}"
    source = sources / f"{name}.glb"
    if not source.is_file():
        raise FileNotFoundError(source)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(source))
    task.set_editor_property("destination_path", destination)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    tools.import_asset_tasks([task])
    meshes = [asset for asset in task.get_objects() if isinstance(asset, unreal.StaticMesh)]
    if len(meshes) != 1:
        raise RuntimeError(f"Expected one mesh from {source.name}, found {len(meshes)}")
    mesh = meshes[0]
    package = f"{destination}/{name}"
    if mesh.get_path_name().split(".")[0] != package and not editor.rename_loaded_asset(mesh, package):
        raise RuntimeError(f"Could not set the package name for {name}")
    is_glass = part in ("Glass", "CupolaGlass")
    settings = mesh.get_editor_property("nanite_settings")
    settings.set_editor_property("enabled", not is_glass)
    settings.set_editor_property("fallback_target", unreal.NaniteFallbackTarget.PERCENT_TRIANGLES)
    settings.set_editor_property("fallback_percent_triangles", 1.0)
    mesh.set_editor_property("nanite_settings", settings)
    mesh.set_material(0, glass if is_glass else surface)
    if not editor.save_loaded_asset(mesh, False):
        raise RuntimeError(f"Could not save {name}")
    unreal.log(f"RIVERFRONT_HUMVEE_MESH {name} bounds={mesh.get_bounding_box()}")
