"""Build the small-arms surface decal with Unreal's PythonScript commandlet."""
import unreal

editor = unreal.EditorAssetLibrary
graph = unreal.MaterialEditingLibrary
dest = "/Game/Riverfront/Effects"
name = "M_BulletImpact"
path = dest + "/" + name
mat = (editor.load_asset(path) if editor.does_asset_exist(path) else
       unreal.AssetToolsHelpers.get_asset_tools().create_asset(
           name, dest, unreal.Material, unreal.MaterialFactoryNew()))
mat.modify()
graph.delete_all_material_expressions(mat)
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)

# DecalColor supplies surface class, per-impact seed and projection axis.
sources = {}
for i, (key, cls) in enumerate((("UV", unreal.MaterialExpressionTextureCoordinate),
                                ("Style", unreal.MaterialExpressionDecalColor),
                                ("Pos", unreal.MaterialExpressionWorldPosition))):
    src = graph.create_material_expression(mat, cls, -780, i*150)
    sources[key] = src
masks = {}
for i, prop in enumerate((unreal.MaterialProperty.MP_BASE_COLOR, unreal.MaterialProperty.MP_OPACITY)):
    mask = graph.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -200, i*150)
    for channel in "rgba":
        mask.set_editor_property(channel, (channel == "a") == bool(i))
    masks[prop] = mask
node = graph.create_material_expression(mat, unreal.MaterialExpressionCustom, -440, 0)
pins = []
for key in ("UV", "Style", "Pos"):
    pin = unreal.CustomInput()
    pin.set_editor_property("input_name", key)
    pins.append(pin)
node.set_editor_property("inputs", pins)
node.set_editor_property("description", "Chipped stone, torn fabric, wood and metal impacts")
node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
node.set_editor_property("code", """
float2 p = UV*2-1;
float seed = Style.g * 37.1;
float stone = 1 - step(0.12, abs(Style.r - 0.33333));
float metal = step(0.85, Style.r);
float wood = 1 - step(0.12, abs(Style.r - 0.66667));
float3 face = abs(normalize(cross(ddx(Pos.xyz), ddy(Pos.xyz)) + 1e-8));
float incidence = Style.b < .25 ? face.x : (Style.b < .75 ? face.y : face.z);
float2 d = p / max(length(p), .001);
float2 u = d * 5.7 + seed;
float rough = sin(u.x*1.4 + u.y)*cos(u.y*2.1) + .55*sin(dot(u,float2(3.9,-2.8)));
float grain = frac(52.982 * frac(dot(floor(p*26 + seed),float2(.06711,.00583))));
float r = length(p);
float rim = r + rough*.086 + (grain-.5)*.13;
float core = 1-smoothstep(.13,.32, r + rough*.027);
float chip = (1-smoothstep(.35,.65,rim)) * (.50 + grain*.43);
float dust = (1-smoothstep(.21,.96,r)) * .23;
float3 exposed = lerp(float3(.12,.066,.029), float3(.35,.31,.25), stone);
exposed = lerp(exposed,float3(.28,.142,.055),wood);
exposed = lerp(exposed,float3(.22,.20,.17),metal);
float3 rgb = lerp(exposed*(.53 + .56*grain),float3(.009,.006,.004),core);
float alpha = max(core*.97, chip*(.66+.3*stone)) + dust;
return float4(rgb, saturate(alpha*1.25)*smoothstep(.2,.58,incidence));
""")
for key, src in sources.items():
    if not graph.connect_material_expressions(src, "", node, key):
        raise RuntimeError("Cannot connect " + key)
for prop, mask in masks.items():
    if not graph.connect_material_expressions(node, "", mask, ""):
        raise RuntimeError("Cannot mask impact output")
    if not graph.connect_material_property(mask, "", prop):
        raise RuntimeError("Cannot connect " + str(prop))
errors = graph.recompile_material(mat)
if errors:
    raise RuntimeError("Impact shader failed: " + str(errors))
if not editor.save_loaded_asset(mat, False):
    raise RuntimeError("Cannot save " + path)
unreal.log("IMPACT_DECAL_SAVED " + path)
