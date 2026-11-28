"""Generate the world-space smoke, dust, and dirt material in Unreal."""

import unreal


name = "M_GrenadeImpact"
folder = "/Game/Riverfront/Effects"
editor = unreal.EditorAssetLibrary
graph = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
material = editor.load_asset(f"{folder}/{name}") if editor.does_asset_exist(f"{folder}/{name}") else (
    tools.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
)
graph.delete_all_material_expressions(material)
material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
material.set_editor_property("two_sided", True)

uv = graph.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -620, 0)
data = graph.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -620, 110)
data.set_editor_property("coordinate_index", 1)
color = graph.create_material_expression(material, unreal.MaterialExpressionVertexColor, -620, 220)
shape = graph.create_material_expression(material, unreal.MaterialExpressionCustom, -350, 90)
pins = []
for name in ("UV", "Particle", "Tint", "Alpha"):
    pin = unreal.CustomInput()
    pin.set_editor_property("input_name", name)
    pins.append(pin)
shape.set_editor_property("inputs", pins)
shape.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
shape.set_editor_property("description", "Soft irregular layers for dust, smoke, and dirt")
shape.set_editor_property("code", """
struct FCloudNoise
{
    float Hash(float2 p)
    {
        p = frac(p * float2(.1031, .1099));
        p += dot(p, p.yx + 34.123);
        return frac(p.x * p.y);
    }
    float Value(float2 p)
    {
        float2 i = floor(p);
        float2 t = frac(p);
        t = t*t*(3 - 2*t);
        return lerp(lerp(Hash(i), Hash(i + float2(1, 0)), t.x),
                    lerp(Hash(i + float2(0, 1)), Hash(i + 1), t.x), t.y);
    }
};
FCloudNoise N;
float2 p = UV * 2 - 1;
float r = length(p);
float2 samplePos = UV + Particle.x * float2(27.3, 13.1);
float lobes = N.Value(samplePos * 5.3);
float mid = N.Value(samplePos * 12.7 + 18.1);
float fine = N.Value(samplePos * 29.0 + 7.7);
float density = .55 * lobes + .30 * mid + .15 * fine;
float outline = r + (density - .46) * .52;
float rim = 1 - smoothstep(.60, .99, r);
float opacity = rim * (1 - smoothstep(.52, .94, outline)) * lerp(.32, 1.0, density);
float light = .68 + lobes * .46 + mid * .21 - p.y * .11;
float chip = 1 - smoothstep(.29, .71, abs(p.x) * .62 + abs(p.y + p.x * .21) + mid * .15);
return float4(Tint * lerp(light, 1.0, Particle.y), Alpha * lerp(opacity, chip, Particle.y));
""")

rgb = graph.create_material_expression(material, unreal.MaterialExpressionComponentMask, -80, 0)
opacity = graph.create_material_expression(material, unreal.MaterialExpressionComponentMask, -80, 170)
for channel in ("r", "g", "b"):
    rgb.set_editor_property(channel, True)
opacity.set_editor_property("a", True)
fade = graph.create_material_expression(material, unreal.MaterialExpressionDepthFade, 120, 170)
fade.set_editor_property("fade_distance_default", 42.0)
if not all((
    graph.connect_material_expressions(uv, "", shape, "UV"),
    graph.connect_material_expressions(data, "", shape, "Particle"),
    graph.connect_material_expressions(color, "", shape, "Tint"),
    graph.connect_material_expressions(color, "A", shape, "Alpha"),
    graph.connect_material_expressions(shape, "", rgb, ""),
    graph.connect_material_expressions(shape, "", opacity, ""),
    graph.connect_material_expressions(opacity, "", fade, "Opacity"),
    graph.connect_material_property(rgb, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR),
    graph.connect_material_property(fade, "", unreal.MaterialProperty.MP_OPACITY),
)):
    raise RuntimeError("Could not connect the grenade impact material.")
graph.recompile_material(material)
if not editor.save_loaded_asset(material, False):
    raise RuntimeError("Could not save the grenade impact material.")
unreal.log("RIVERFRONT_GRENADE_IMPACT_MATERIAL " + material.get_path_name())
