"""Generate the per-fragment distance atmospheric fog post-process material in Unreal.

Creates /Game/Riverfront/Effects/M_RiverfrontDistanceFog (MaterialDomain=MD_PostProcess,
BlendableLocation=BL_SceneColorBeforeDOF) supporting:
  - Configurable falloff model: 0=Linear, 1=Exponential, 2=Exponential Squared
  - Exposed parameters: FogFalloffMode, FogStart, FogEnd, FogDensity, FogColor,
    FarClipDist, SkyHorizonHeight
  - Seamless skybox/atmosphere horizon continuity (no hard clipping seam at FarClip)
  - Clean execution before translucency and UI layers so alpha blending is preserved
"""

import unreal


ASSET_NAME = "M_RiverfrontDistanceFog"
ASSET_FOLDER = "/Game/Riverfront/Effects"
ASSET_PATH = f"{ASSET_FOLDER}/{ASSET_NAME}"

editor = unreal.EditorAssetLibrary
graph = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

material = (
    editor.load_asset(ASSET_PATH)
    if editor.does_asset_exist(ASSET_PATH)
    else tools.create_asset(ASSET_NAME, ASSET_FOLDER, unreal.Material, unreal.MaterialFactoryNew())
)
graph.delete_all_material_expressions(material)

# Post-process material running BEFORE AfterDOF translucency, tonemapping, and UI layers
# so transparent particles/smoke and HUD widgets never break alpha blending with the Z-buffer fog pass.
material.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
material.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_BEFORE_DOF)

# Scene inputs (SceneColor + View-Space Z-buffer SceneDepth + reconstructed WorldPos + Camera)
scene_color = graph.create_material_expression(material, unreal.MaterialExpressionSceneTexture, -760, -240)
scene_color.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)

scene_depth = graph.create_material_expression(material, unreal.MaterialExpressionSceneTexture, -760, -80)
scene_depth.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_SCENE_DEPTH)

world_pos = graph.create_material_expression(material, unreal.MaterialExpressionWorldPosition, -760, 80)
cam_pos = graph.create_material_expression(material, unreal.MaterialExpressionCameraPositionWS, -760, 180)
cam_vec = graph.create_material_expression(material, unreal.MaterialExpressionCameraVectorWS, -760, 280)

# Exposed shader parameters
def make_scalar(name: str, default_value: float, x: int, y: int):
    node = graph.create_material_expression(material, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", float(default_value))
    return node

p_mode = make_scalar("FogFalloffMode", 2.0, -520, 120)          # 0=Linear, 1=Exp, 2=Exp2
p_start = make_scalar("FogStart", 9500.0, -520, 210)            # cm (95 m)
p_end = make_scalar("FogEnd", 22500.0, -520, 300)               # cm (225 m)
p_density = make_scalar("FogDensity", 0.00020, -520, 390)       # 1/cm
p_far_clip = make_scalar("FarClipDist", 23100.0, -520, 480)     # cm (fogEnd + safety margin)
p_sky_elev = make_scalar("SkyHorizonHeight", 0.22, -520, 570)   # horizon blend elevation

p_color = graph.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -520, 660)
p_color.set_editor_property("parameter_name", "FogColor")
p_color.set_editor_property("default_value", unreal.LinearColor(0.56, 0.66, 0.76, 1.0))

# Custom HLSL per-fragment distance fog + skybox horizon integration
custom = graph.create_material_expression(material, unreal.MaterialExpressionCustom, -140, 120)
input_names = (
    "SceneColor",
    "SceneDepth",
    "WorldPos",
    "CamPos",
    "CamVec",
    "FogFalloffMode",
    "FogStart",
    "FogEnd",
    "FogDensity",
    "FarClipDist",
    "SkyHorizonHeight",
    "FogColor",
)
pins = []
for pin_name in input_names:
    pin = unreal.CustomInput()
    pin.set_editor_property("input_name", pin_name)
    pins.append(pin)
custom.set_editor_property("inputs", pins)
custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
custom.set_editor_property("description", "Per-fragment distance atmospheric fog with skybox horizon blend")
custom.set_editor_property(
    "code",
    """
// View-space depth from Z-buffer (cm) & radial camera-to-fragment distance (cm)
float viewZ = SceneDepth.x;
float farClip = max(FarClipDist, FogEnd + 100.0);

// Detect skybox / far-clipped pixels cleanly:
// In reversed-Z (finite or infinite), far-clipped/background pixels either have
// SceneDepth near/beyond FarClip or enormous depth (infinite sky).
bool bIsSky = (viewZ <= 0.0) || (viewZ >= farClip * 0.992) || (viewZ > 1.0e6);

// Camera-to-pixel ray direction in world space (CamVec points from pixel toward camera in UE)
float3 rayDir = normalize(-CamVec);

if (bIsSky)
{
    // Seamlessly blend skybox/atmosphere into FogColor at the horizon (elev <= 0),
    // preserving upper SkyAtmosphere & volumetric clouds with zero clipping seam.
    float hBand = max(SkyHorizonHeight, 0.02);
    float elev = saturate(rayDir.z);
    float horizonFactor = pow(1.0 - saturate(elev / hBand), 2.1);
    return lerp(SceneColor.rgb, FogColor.rgb, horizonFactor);
}

// Radial distance from camera to fragment avoids fog distance shifting when yawing camera
float radialDist = length(WorldPos - CamPos);
// Use max of radial & view-space depth clamped cleanly inside [0, farClip]
float fragDist = clamp(max(radialDist, viewZ), 0.0, farClip);

float span = max(FogEnd - FogStart, 1.0);
float d = max(0.0, fragDist - FogStart);
float fogFactor = 0.0;

if (FogFalloffMode < 0.5)
{
    // 0: Linear falloff
    fogFactor = saturate(d / span);
}
else if (FogFalloffMode < 1.5)
{
    // 1: Exponential falloff (normalized so opacity reaches 100% cleanly at FogEnd)
    float k = max(FogDensity, 1.0e-6);
    float rawVal = 1.0 - exp(-d * k);
    float maxVal = max(1.0 - exp(-span * k), 1.0e-4);
    fogFactor = saturate(rawVal / maxVal);
}
else
{
    // 2: Exponential Squared falloff (normalized to reach 100% at FogEnd to hide pop-in)
    float k = max(FogDensity, 1.0e-6);
    float x = d * k;
    float xMax = span * k;
    float rawVal = 1.0 - exp(-(x * x));
    float maxVal = max(1.0 - exp(-(xMax * xMax)), 1.0e-4);
    fogFactor = saturate(rawVal / maxVal);
}

// Gentle height attenuation so high aerial units above the valley floor retain slightly clearer visibility
// while still hitting 100% opacity by FogEnd so far-clipping never pops.
float edgeLock = smoothstep(0.86, 1.0, saturate(d / span));
float heightAtten = saturate(1.0 - max(WorldPos.z - 2500.0, 0.0) / 28000.0);
fogFactor = saturate(lerp(fogFactor * lerp(0.82, 1.0, heightAtten), 1.0, edgeLock));

return lerp(SceneColor.rgb, FogColor.rgb, fogFactor);
""",
)

connections = [
    (scene_color, "Color", custom, "SceneColor"),
    (scene_depth, "Color", custom, "SceneDepth"),
    (world_pos, "", custom, "WorldPos"),
    (cam_pos, "", custom, "CamPos"),
    (cam_vec, "", custom, "CamVec"),
    (p_mode, "", custom, "FogFalloffMode"),
    (p_start, "", custom, "FogStart"),
    (p_end, "", custom, "FogEnd"),
    (p_density, "", custom, "FogDensity"),
    (p_far_clip, "", custom, "FarClipDist"),
    (p_sky_elev, "", custom, "SkyHorizonHeight"),
    (p_color, "", custom, "FogColor"),
]

for src, src_pin, dst, dst_pin in connections:
    if not graph.connect_material_expressions(src, src_pin, dst, dst_pin):
        raise RuntimeError(f"Failed connecting {src.get_name()}.{src_pin} -> {dst_pin}")

if not graph.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
    raise RuntimeError("Failed connecting custom fog output to Emissive Color")

graph.recompile_material(material)
if not editor.save_loaded_asset(material, False):
    raise RuntimeError("Failed saving M_RiverfrontDistanceFog")

unreal.log("RIVERFRONT_DISTANCE_FOG_MATERIAL " + material.get_path_name())
