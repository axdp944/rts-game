"""Import riverfront PBR maps and build the Unreal material assets and level."""

from pathlib import Path

import unreal

ASSETS = "/Game/Riverfront"
MATERIALS = f"{ASSETS}/Materials"
TEXTURES = f"{ASSETS}/Textures"
SOURCE = Path(unreal.Paths.project_intermediate_dir()).resolve() / "RiverfrontSources"
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
LIB = unreal.MaterialEditingLibrary
EDITOR = unreal.EditorAssetLibrary
PROP = unreal.MaterialProperty
SAMPLE = unreal.MaterialSamplerType

# Texture dimensions in centimeters. Ground and water multiply the mesh's vertex tint.
SURFACES = {
    "Grass": (220, (0.78, 0.85, 0.70), True),
    "Asphalt": (470, (0.65, 0.73, 0.77), False),
    "Concrete": (385, (0.72, 0.76, 0.74), False),
    "Brick": (360, (0.76, 0.70, 0.64), False),
    "Roof": (625, (0.53, 0.61, 0.69), False),
    "Siding": (410, (0.70, 0.80, 0.74), False),
    "Gravel": (320, (0.58, 0.62, 0.54), False),
}
PALETTE = {
    "Steel": ("536064", 0.46, 0.58),
    "Paint": ("98845d", 0.72, 0.06),
    "Marking": ("c6bfa8", 0.87, 0.0),
    "Dark": ("292c2b", 0.84, 0.0),
    "Glass": ("2c4147", 0.22, 0.32),
    "Light": ("e2b885", 0.43, 0.0, 2.0),
    "Rust": ("805448", 0.8, 0.28),
    "Navy": ("495b65", 0.62, 0.19),
    "Olive": ("444c38", 0.7, 0.2),
    "OliveLight": ("65674d", 0.76, 0.03),
    "Skin": ("b48c71", 0.88, 0.0),
    "Sand": ("9b9374", 0.86, 0.0),
    "Bark": ("514638", 0.93, 0.0),
    "LeafDark": ("394b2e", 0.89, 0.0),
    "Leaf": ("55683b", 0.9, 0.0),
    "LeafGold": ("777b4a", 0.9, 0.0),
    "Stone": ("777975", 0.89, 0.0),
}


def asset(name, folder, kind, factory):
    path = f"{folder}/{name}"
    if EDITOR.does_asset_exist(path):
        return EDITOR.load_asset(path)
    return TOOLS.create_asset(name, folder, kind, factory)


def material(name, instanced=False):
    mat = asset(name, MATERIALS, unreal.Material, unreal.MaterialFactoryNew())
    LIB.delete_all_material_expressions(mat)
    if instanced:
        LIB.set_base_material_usage(mat, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    return mat


def node(mat, kind, x, y, **properties):
    expression = LIB.create_material_expression(mat, kind, x, y)
    for key, value in properties.items():
        expression.set_editor_property(key, value)
    return expression


def connect(a, b, slot, output=""):
    if not LIB.connect_material_expressions(a, output, b, slot):
        raise RuntimeError(f"Could not connect {a.get_name()} to {b.get_name()} {slot}")


def output(expression, slot, pin=""):
    if not LIB.connect_material_property(expression, pin, slot):
        raise RuntimeError(f"Could not connect {expression.get_name()} to {slot}")


def scalar(mat, value, x, y):
    return node(mat, unreal.MaterialExpressionConstant, x, y, r=value)


def rgb(mat, values, x, y):
    return node(mat, unreal.MaterialExpressionConstant3Vector, x, y,
                constant=unreal.LinearColor(*values, 1.0))


def multiply(mat, a, b, x, y, first_pin="", second_pin=""):
    both = node(mat, unreal.MaterialExpressionMultiply, x, y)
    connect(a, both, "A", first_pin)
    connect(b, both, "B", second_pin)
    return both


def save(mat):
    LIB.recompile_material(mat)
    if not EDITOR.save_loaded_asset(mat, False):
        raise RuntimeError(f"Could not save {mat.get_name()}")


def import_textures():
    tasks = []
    for name in SURFACES:
        for channel in ("Color", "Normal", "Roughness"):
            label = f"T_{name}_{channel}"
            if EDITOR.does_asset_exist(f"{TEXTURES}/{label}"):
                continue
            filename = SOURCE / f"{label}.jpg"
            if not filename.is_file():
                raise RuntimeError(f"Missing source {filename}")
            task = unreal.AssetImportTask()
            task.set_editor_property("filename", str(filename))
            task.set_editor_property("destination_path", TEXTURES)
            task.set_editor_property("automated", True)
            task.set_editor_property("save", True)
            tasks.append(task)
    if tasks:
        TOOLS.import_asset_tasks(tasks)
    for name in SURFACES:
        for channel in ("Normal", "Roughness"):
            tex = EDITOR.load_asset(f"{TEXTURES}/T_{name}_{channel}")
            if not tex:
                raise RuntimeError(f"Missing imported map {name} {channel}")
            tex.set_editor_property("srgb", False)
            compression = (unreal.TextureCompressionSettings.TC_NORMALMAP if channel == "Normal"
                           else unreal.TextureCompressionSettings.TC_MASKS)
            tex.set_editor_property("compression_settings", compression)
            EDITOR.save_loaded_asset(tex, False)


def aligned(mat, name, channel, size, y):
    normal = channel == "Normal"
    kind = "WorldAlignedNormal" if normal else "WorldAlignedTexture"
    fn = unreal.load_asset(f"/Engine/Functions/Engine_MaterialFunctions01/Texturing/{kind}")
    projection = node(mat, unreal.MaterialExpressionMaterialFunctionCall, -780, y,
                      material_function=fn)
    tex = EDITOR.load_asset(f"{TEXTURES}/T_{name}_{channel}")
    if not tex:
        raise RuntimeError(f"Missing imported map {name} {channel}")
    sampler = {"Color": SAMPLE.SAMPLERTYPE_COLOR, "Normal": SAMPLE.SAMPLERTYPE_NORMAL,
               "Roughness": SAMPLE.SAMPLERTYPE_MASKS}[channel]
    texture = node(mat, unreal.MaterialExpressionTextureObject, -1160, y,
                   texture=tex, sampler_type=sampler)
    connect(texture, projection, "TextureObject")
    connect(size, projection, "TextureSize")
    return projection


def surfaces():
    for name, (meters, tint, vertex_tint) in SURFACES.items():
        mat = material(f"M_{name}", instanced=name != "Grass")
        mat.set_editor_property("tangent_space_normal", False)
        size = rgb(mat, (meters, meters, meters), -1200, -320)
        color = aligned(mat, name, "Color", size, -240)
        normal = aligned(mat, name, "Normal", size, 170)
        roughness = aligned(mat, name, "Roughness", size, 560)
        tinted = multiply(mat, color, rgb(mat, tint, -660, -430), -450, -200, "XYZ Texture")
        if vertex_tint:
            vertex = node(mat, unreal.MaterialExpressionVertexColor, -420, -425)
            tinted = multiply(mat, tinted, vertex, -220, -200, second_pin="")
        output(tinted, PROP.MP_BASE_COLOR)
        output(normal, PROP.MP_NORMAL, "XYZ Texture")
        mask = node(mat, unreal.MaterialExpressionComponentMask, -360, 560, r=True)
        connect(roughness, mask, "", "XYZ Texture")
        output(mask, PROP.MP_ROUGHNESS)
        if name in {"Roof", "Siding"}:
            output(scalar(mat, 0.22, -250, 300), PROP.MP_METALLIC)
        save(mat)
        unreal.log(f"Riverfront material ready: {name}")


def linear(hex_value):
    channels = [int(hex_value[i:i+2], 16) / 255 for i in (0, 2, 4)]
    values = [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in channels]
    return unreal.LinearColor(*values, 1.0)


def palette():
    base = material("M_Palette", instanced=True)
    tint = node(base, unreal.MaterialExpressionVectorParameter, -500, -200,
                parameter_name="Tint", default_value=linear("777777"))
    output(tint, PROP.MP_BASE_COLOR)
    for y, name, value, slot in [
        (55, "Roughness", 0.75, PROP.MP_ROUGHNESS),
        (175, "Metallic", 0.0, PROP.MP_METALLIC),
    ]:
        param = node(base, unreal.MaterialExpressionScalarParameter, -450, y,
                     parameter_name=name, default_value=value)
        output(param, slot)
    glow = node(base, unreal.MaterialExpressionScalarParameter, -500, -65,
                parameter_name="Emission", default_value=0.0)
    output(multiply(base, tint, glow, -230, -100), PROP.MP_EMISSIVE_COLOR)
    save(base)
    for name, (color, rough, metal, *emission) in PALETTE.items():
        instance = asset(f"M_{name}", MATERIALS, unreal.MaterialInstanceConstant,
                         unreal.MaterialInstanceConstantFactoryNew())
        LIB.set_material_instance_parent(instance, base)
        LIB.set_material_instance_vector_parameter_value(instance, "Tint", linear(color))
        LIB.set_material_instance_scalar_parameter_value(instance, "Roughness", rough)
        LIB.set_material_instance_scalar_parameter_value(instance, "Metallic", metal)
        LIB.set_material_instance_scalar_parameter_value(instance, "Emission", emission[0] if emission else 0.0)
        EDITOR.save_loaded_asset(instance, False)


def water():
    mat = material("M_Water")
    mat.set_editor_property("two_sided", True)
    vertex = node(mat, unreal.MaterialExpressionVertexColor, -480, -270)
    output(vertex, PROP.MP_BASE_COLOR)
    output(scalar(mat, 0.29, -290, -40), PROP.MP_ROUGHNESS)
    output(scalar(mat, 0.68, -290, 80), PROP.MP_SPECULAR)
    controls = []
    for name in ("Position", "Phase"):
        item = unreal.CustomInput()
        item.set_editor_property("input_name", name)
        controls.append(item)
    ripple = node(mat, unreal.MaterialExpressionCustom, -370, 230,
                  description="River surface ripples",
                  output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                  inputs=controls,
                  code="""float2 P = Position.xy * 0.011;
P += float2(sin(P.y*.18), cos(P.x*.16)) * 1.1;
float U = sin(dot(P, float2(1.18, .34)) + Phase * 1.2);
float V = sin(dot(P, float2(-.46, 1.97)) - Phase * .85);
float W = sin(dot(P, float2(3.12, 1.62)) + Phase * 1.7);
return normalize(float3(U*.059 + V*.038, V*.041 + W*.025, 1));""")
    world = node(mat, unreal.MaterialExpressionWorldPosition, -650, 220)
    time = node(mat, unreal.MaterialExpressionTime, -650, 400)
    connect(world, ripple, "Position")
    connect(time, ripple, "Phase")
    output(ripple, PROP.MP_NORMAL)
    save(mat)


import_textures()
surfaces()
palette()
water()
level = "/Game/Maps/Riverfront"
if not EDITOR.does_asset_exist(level):
    if not unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).new_level(level):
        raise RuntimeError(f"Could not create {level}")
unreal.log("RIVERFRONT_ASSETS_READY")
