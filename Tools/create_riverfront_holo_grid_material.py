"""Generate the translucent 3D holographic tactical grid material (/Game/Riverfront/Effects/M_HoloGrid).

Supports three procedural holographic modes encoded in UV1.x:
  0.0 = Terrain-hugging ground holo ribbon (double-rail bloom + segmented data-track texture + energy sweep)
  1.0 = 3D vertical hologram curtain fin (horizontal laser scanlines + vertical telemetry ticks + upward fade)
  2.0 = Major 50m intersection holo-pad / reticle node

UV1.y encodes tier: 1.0 = Major (50m), 0.0 = Minor (5m).
VertexColor RGB tints the hologram and VertexColor A controls exact translucency.
"""

import unreal

NAME = "M_HoloGrid"
FOLDER = "/Game/Riverfront/Effects"
editor = unreal.EditorAssetLibrary
graph = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

material = (
    editor.load_asset(f"{FOLDER}/{NAME}")
    if editor.does_asset_exist(f"{FOLDER}/{NAME}")
    else tools.create_asset(NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
)
graph.delete_all_material_expressions(material)
material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
material.set_editor_property("two_sided", True)

uv0 = graph.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -640, -60)
uv0.set_editor_property("coordinate_index", 0)
uv1 = graph.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -640, 60)
uv1.set_editor_property("coordinate_index", 1)
vcol = graph.create_material_expression(material, unreal.MaterialExpressionVertexColor, -640, 180)
time_expr = graph.create_material_expression(material, unreal.MaterialExpressionTime, -640, 300)

custom = graph.create_material_expression(material, unreal.MaterialExpressionCustom, -320, 80)
pins = []
for pin_name in ("UV0", "UV1", "Tint", "Alpha", "Time"):
    pin = unreal.CustomInput()
    pin.set_editor_property("input_name", pin_name)
    pins.append(pin)
custom.set_editor_property("inputs", pins)
custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
custom.set_editor_property("description", "Procedural 3D holographic tactical grid ribbon, vertical scanline fin, and node")
custom.set_editor_property(
    "code",
    """
float mode = UV1.x;
float tier = UV1.y; // 1.0 = Major, 0.0 = Minor

// Subtle procedural micro-grain hash for graphic hologram texture
float2 cell = floor(float2(UV0.x * 16.0, UV0.y * 16.0));
float grain = frac(sin(dot(cell, float2(127.1, 311.7))) * 43758.5453);
float holoNoise = 0.82 + 0.18 * grain;

// Slow travelling tactical scan pulse along grid length
float sweep = 0.80 + 0.20 * pow(0.5 + 0.5 * sin(UV0.x * 0.28 - Time * 1.35), 4.0);

float3 outCol = Tint;
float outAlpha = 0.0;

if (mode < 0.5)
{
    // MODE 0: Terrain-hugging ground holographic ribbon (UV0.x = metres along line, UV0.y = 0..1 across width)
    float d = abs(UV0.y - 0.5) * 2.0; // 0 center .. 1 outer edge
    float core = exp(-d * d * 10.5);
    float rails = exp(-pow((d - 0.64) * 7.5, 2.0)) * 0.65;
    float halo = exp(-d * d * 3.0) * 0.34;

    // Macro-readable graphic hologram texture (clearly visible from both high tactical & low camera!):
    // - 3.5m tactical segmented dash bars + crisp 0.7m notch gaps + bright 10m calibration pulses + diagonal tech weave
    float segScale = tier > 0.5 ? 0.28 : 0.62;
    float segPhase = frac(UV0.x * segScale);
    float mainBar = smoothstep(0.03, 0.08, segPhase) * (1.0 - smoothstep(0.72, 0.78, segPhase));
    float subDot  = smoothstep(0.83, 0.87, segPhase) * (1.0 - smoothstep(0.92, 0.96, segPhase));
    float dashMask = saturate(mainBar + subDot * 0.90);
    float calTick = smoothstep(0.95, 0.992, abs(sin(UV0.x * 0.314159265))); // crisp tick every 10m
    float diagWeave = 0.70 + 0.30 * sin(UV0.x * 4.2 + UV0.y * 14.0);

    float pattern = lerp(0.20, 1.0, dashMask) * diagWeave + calTick * 0.60;
    float crossProfile = core * pattern + rails * lerp(0.32, 1.0, mainBar) + halo * lerp(0.45, 0.92, mainBar);
    float edgeFade = 1.0 - smoothstep(0.86, 1.0, d);

    float hotCore = saturate(core * mainBar * 0.90 + calTick * core);
    outCol = lerp(Tint * 0.92, Tint * 1.85 + float3(0.28, 0.48, 0.50), hotCore) * sweep * holoNoise;
    outAlpha = saturate(crossProfile * edgeFade * Alpha * sweep);
}
else if (mode < 1.5)
{
    // MODE 1: 3D Vertical Hologram Curtain Fin (UV0.x = metres along line, UV0.y = 0 ground .. 1 top)
    float h = saturate(UV0.y);
    float baseGlow = exp(-h * 6.5) * 0.95;
    float bodyFade = pow(1.0 - h, 1.85);

    // Crisp horizontal laser scanlines + animated upward drift + vertical holo-ribs every 5m
    float scanlines = 0.34 + 0.66 * pow(0.5 + 0.5 * sin(h * (tier > 0.5 ? 36.0 : 22.0) - Time * 2.6), 2.0);
    float vRib = smoothstep(0.90, 0.985, abs(sin(UV0.x * 0.6283185))); // crisp vertical holo rib every 5m
    float diagScan = 0.68 + 0.32 * sin(UV0.x * 3.8 + h * 14.0);
    float segScale = tier > 0.5 ? 0.28 : 0.62;
    float segPhase = frac(UV0.x * segScale);
    float dash = lerp(0.22, 1.0, smoothstep(0.04, 0.10, segPhase) * (1.0 - smoothstep(0.74, 0.82, segPhase)));

    float finMask = (baseGlow * 0.90 + bodyFade * scanlines * (0.64 + 0.72 * vRib)) * dash * diagScan;
    finMask *= smoothstep(1.0, 0.80, h);

    outCol = lerp(Tint * 0.82, Tint * 1.55 + float3(0.18, 0.34, 0.36), saturate(baseGlow * 0.65 + vRib * 0.55)) * sweep * holoNoise;
    outAlpha = saturate(finMask * Alpha * sweep);
}
else
{
    // MODE 2: Major 50m Intersection Holo-Pad / Reticle Node (UV0 = 0..1 quad)
    float2 p = UV0 * 2.0 - 1.0;
    float r = length(p);
    float2 ap = abs(p);

    // Thin outer calibration ring + corner brackets + inner crisp crosshair
    float ring = exp(-pow((r - 0.74) * 14.0, 2.0)) * 0.72;
    float innerRing = exp(-pow((r - 0.24) * 18.0, 2.0)) * 0.55;
    float crossX = exp(-pow(ap.y * 22.0, 2.0)) * smoothstep(0.92, 0.16, ap.x) * (1.0 - smoothstep(0.0, 0.12, ap.x) * 0.45);
    float crossY = exp(-pow(ap.x * 22.0, 2.0)) * smoothstep(0.92, 0.16, ap.y) * (1.0 - smoothstep(0.0, 0.12, ap.y) * 0.45);
    float cornerBox = max(
        exp(-pow((ap.x - 0.82) * 18.0, 2.0)) * step(0.45, ap.y) * step(ap.y, 0.85),
        exp(-pow((ap.y - 0.82) * 18.0, 2.0)) * step(0.45, ap.x) * step(ap.x, 0.85)
    );
    float pulse = 0.84 + 0.16 * sin(Time * 2.4);
    float shape = saturate(ring + innerRing + max(crossX, crossY) * 0.85 + cornerBox * 0.90) * (1.0 - smoothstep(0.88, 1.0, r));
    outCol = (Tint * 1.35 + float3(0.18, 0.34, 0.36)) * pulse * holoNoise;
    outAlpha = saturate(shape * Alpha * pulse);
}

return float4(outCol, outAlpha);
""",
)

rgb = graph.create_material_expression(material, unreal.MaterialExpressionComponentMask, 40, 0)
alpha_mask = graph.create_material_expression(material, unreal.MaterialExpressionComponentMask, 40, 160)
for ch in ("r", "g", "b"):
    rgb.set_editor_property(ch, True)
alpha_mask.set_editor_property("a", True)

if not all(
    (
        graph.connect_material_expressions(uv0, "", custom, "UV0"),
        graph.connect_material_expressions(uv1, "", custom, "UV1"),
        graph.connect_material_expressions(vcol, "", custom, "Tint"),
        graph.connect_material_expressions(vcol, "A", custom, "Alpha"),
        graph.connect_material_expressions(time_expr, "", custom, "Time"),
        graph.connect_material_expressions(custom, "", rgb, ""),
        graph.connect_material_expressions(custom, "", alpha_mask, ""),
        graph.connect_material_property(rgb, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR),
        graph.connect_material_property(alpha_mask, "", unreal.MaterialProperty.MP_OPACITY),
    )
):
    raise RuntimeError("Could not connect M_HoloGrid material expressions.")

graph.recompile_material(material)
if not editor.save_loaded_asset(material, False):
    raise RuntimeError("Could not save M_HoloGrid.")
unreal.log("RIVERFRONT_HOLO_GRID_MATERIAL " + material.get_path_name())
