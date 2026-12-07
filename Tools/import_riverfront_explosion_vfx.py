"""Import 3D Cycles volumetric explosion flipbooks, shockwave ring & crater decal and build UE 5.8 shaders.

Run with:
  UnrealEditor-Cmd.exe ModernCombatRTS.uproject -run=pythonscript -script=Tools/import_riverfront_explosion_vfx.py
"""

from pathlib import Path
import unreal


ROOT = Path(unreal.Paths.project_dir()).resolve()
SRC_DIR = ROOT / "Intermediate/RiverfrontSources/Effects"
FX_DEST = "/Game/Riverfront/Effects"
EDITOR = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
GRAPH = unreal.MaterialEditingLibrary


def import_texture(filename: str, asset_name: str, srgb: bool = True) -> unreal.Texture2D:
    src = SRC_DIR / filename
    if not src.is_file():
        raise FileNotFoundError(f"Missing VFX texture: {src}")
    task = unreal.AssetImportTask()
    task.filename = str(src)
    task.destination_path = FX_DEST
    task.destination_name = asset_name
    task.automated = True
    task.replace_existing = True
    task.save = True
    TOOLS.import_asset_tasks([task])
    tex = EDITOR.load_asset(f"{FX_DEST}/{asset_name}")
    if not tex:
        raise RuntimeError(f"Failed to load imported texture {asset_name}")
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("never_stream", True)
    tex.set_editor_property("srgb", srgb)
    EDITOR.save_loaded_asset(tex, False)
    unreal.log(f"VFX_TEX_IMPORTED {tex.get_path_name()}")
    return tex


def _link(expr_a, out_a, expr_b, in_b):
    if not GRAPH.connect_material_expressions(expr_a, out_a, expr_b, in_b):
        raise RuntimeError(f"Failed linking {expr_a}.{out_a} -> {expr_b}.{in_b}")


def _link_prop(expr, out_name, prop):
    if not GRAPH.connect_material_property(expr, out_name, prop):
        raise RuntimeError(f"Failed linking {expr}.{out_name} -> {prop}")


def _build_subuv_coords(mat, uv0_node, frame_node, grid_size: float, x_off: int, y_off: int):
    """Build native UE nodes converting (UV0 in [0..1], integer FrameIdx in [0..35]) -> 6x6 atlas UV."""
    # col = fmod(frame, 6), row = floor(frame / 6)
    c_grid = GRAPH.create_material_expression(mat, unreal.MaterialExpressionConstant, x_off - 420, y_off + 60)
    c_grid.set_editor_property("r", grid_size)

    fmod_col = GRAPH.create_material_expression(mat, unreal.MaterialExpressionFmod, x_off - 260, y_off)
    _link(frame_node, "", fmod_col, "A")
    _link(c_grid, "", fmod_col, "B")

    div_row = GRAPH.create_material_expression(mat, unreal.MaterialExpressionDivide, x_off - 260, y_off + 110)
    _link(frame_node, "", div_row, "A")
    _link(c_grid, "", div_row, "B")

    floor_row = GRAPH.create_material_expression(mat, unreal.MaterialExpressionFloor, x_off - 120, y_off + 110)
    _link(div_row, "", floor_row, "")

    col_row = GRAPH.create_material_expression(mat, unreal.MaterialExpressionAppendVector, x_off + 20, y_off + 30)
    _link(fmod_col, "", col_row, "A")
    _link(floor_row, "", col_row, "B")

    # atlas_uv = (uv0 + float2(col, row)) / 6.0
    add_uv = GRAPH.create_material_expression(mat, unreal.MaterialExpressionAdd, x_off + 160, y_off)
    _link(uv0_node, "", add_uv, "A")
    _link(col_row, "", add_uv, "B")

    inv_grid = GRAPH.create_material_expression(mat, unreal.MaterialExpressionConstant, x_off + 160, y_off + 110)
    inv_grid.set_editor_property("r", 1.0 / grid_size)

    atlas_uv = GRAPH.create_material_expression(mat, unreal.MaterialExpressionMultiply, x_off + 300, y_off + 20)
    _link(add_uv, "", atlas_uv, "A")
    _link(inv_grid, "", atlas_uv, "B")
    return atlas_uv


def build_flipbook_material(mat_name: str, tex: unreal.Texture2D, fire_hdr_gain: float, depth_fade_cm: float) -> None:
    """Create smooth frame-blended 6x6 Sub-UV volumetric explosion material with selective HDR fire bloom."""
    path = f"{FX_DEST}/{mat_name}"
    if EDITOR.does_asset_exist(path):
        EDITOR.delete_asset(path)
    mat = TOOLS.create_asset(mat_name, FX_DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    uv0 = GRAPH.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1200, -180)
    uv0.set_editor_property("coordinate_index", 0)
    uv1 = GRAPH.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1380, 120)
    uv1.set_editor_property("coordinate_index", 1)

    # UV1.x = continuous frame 0.0..35.0, UV1.y = HDR fire intensity multiplier (0.0..1.5)
    uv1_r = GRAPH.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -1200, 80)
    uv1_r.set_editor_property("r", True)
    uv1_r.set_editor_property("g", False)
    uv1_r.set_editor_property("b", False)
    uv1_r.set_editor_property("a", False)
    _link(uv1, "", uv1_r, "")

    uv1_g = GRAPH.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -1200, 240)
    uv1_g.set_editor_property("r", False)
    uv1_g.set_editor_property("g", True)
    uv1_g.set_editor_property("b", False)
    uv1_g.set_editor_property("a", False)
    _link(uv1, "", uv1_g, "")

    # Frame0 = floor(clamp(UV1.x, 0, 35)), Frame1 = min(Frame0 + 1, 35), Blend = frac(UV1.x)
    clamp_f = GRAPH.create_material_expression(mat, unreal.MaterialExpressionClamp, -1040, 80)
    clamp_f.set_editor_property("min_default", 0.0)
    clamp_f.set_editor_property("max_default", 35.0)
    _link(uv1_r, "", clamp_f, "")

    frame0 = GRAPH.create_material_expression(mat, unreal.MaterialExpressionFloor, -880, 0)
    _link(clamp_f, "", frame0, "")

    blend_t = GRAPH.create_material_expression(mat, unreal.MaterialExpressionFrac, -880, 140)
    _link(clamp_f, "", blend_t, "")

    frame0_plus1 = GRAPH.create_material_expression(mat, unreal.MaterialExpressionAdd, -740, 260)
    frame0_plus1.set_editor_property("const_b", 1.0)
    _link(frame0, "", frame0_plus1, "A")

    frame1 = GRAPH.create_material_expression(mat, unreal.MaterialExpressionClamp, -600, 260)
    frame1.set_editor_property("min_default", 0.0)
    frame1.set_editor_property("max_default", 35.0)
    _link(frame0_plus1, "", frame1, "")

    uv_a = _build_subuv_coords(mat, uv0, frame0, 6.0, -420, -240)
    uv_b = _build_subuv_coords(mat, uv0, frame1, 6.0, -420, 140)

    tex_a = GRAPH.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -40, -240)
    tex_a.set_editor_property("texture", tex)
    _link(uv_a, "", tex_a, "UVs")

    tex_b = GRAPH.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -40, 80)
    tex_b.set_editor_property("texture", tex)
    _link(uv_b, "", tex_b, "UVs")

    lerp_rgb = GRAPH.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, 220, -120)
    _link(tex_a, "", lerp_rgb, "A")
    _link(tex_b, "", lerp_rgb, "B")
    _link(blend_t, "", lerp_rgb, "Alpha")

    lerp_a = GRAPH.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, 220, 120)
    _link(tex_a, "A", lerp_a, "A")
    _link(tex_b, "A", lerp_a, "B")
    _link(blend_t, "", lerp_a, "Alpha")

    # ACES-Safe Selective Saturated Fire Glow (ZERO pastel peach/cream blowout!):
    # Only the hottest saturated core pockets (R - B > 0.24 and R > 0.45) receive additive saturated
    # deep orange-amber HDR glow; cool grey/charcoal cauliflower smoke stays 100% crisp & un-bleached!
    mask_r = GRAPH.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 380, -340)
    mask_r.set_editor_property("r", True)
    mask_r.set_editor_property("g", False)
    mask_r.set_editor_property("b", False)
    mask_r.set_editor_property("a", False)
    _link(lerp_rgb, "", mask_r, "")

    mask_b = GRAPH.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 380, -240)
    mask_b.set_editor_property("r", False)
    mask_b.set_editor_property("g", False)
    mask_b.set_editor_property("b", True)
    mask_b.set_editor_property("a", False)
    _link(lerp_rgb, "", mask_b, "")

    r_minus_b = GRAPH.create_material_expression(mat, unreal.MaterialExpressionSubtract, 520, -310)
    _link(mask_r, "", r_minus_b, "A")
    _link(mask_b, "", r_minus_b, "B")

    rb_thresh = GRAPH.create_material_expression(mat, unreal.MaterialExpressionSubtract, 620, -310)
    rb_thresh.set_editor_property("const_b", 0.24)
    _link(r_minus_b, "", rb_thresh, "A")

    warm_mul = GRAPH.create_material_expression(mat, unreal.MaterialExpressionMultiply, 730, -310)
    warm_mul.set_editor_property("const_b", 3.2)
    _link(rb_thresh, "", warm_mul, "A")

    warm_sat = GRAPH.create_material_expression(mat, unreal.MaterialExpressionSaturate, 840, -310)
    _link(warm_mul, "", warm_sat, "")

    r_sub = GRAPH.create_material_expression(mat, unreal.MaterialExpressionSubtract, 520, -430)
    r_sub.set_editor_property("const_b", 0.44)
    _link(mask_r, "", r_sub, "A")

    r_gain = GRAPH.create_material_expression(mat, unreal.MaterialExpressionMultiply, 660, -430)
    r_gain.set_editor_property("const_b", 2.5)
    _link(r_sub, "", r_gain, "A")

    r_sat = GRAPH.create_material_expression(mat, unreal.MaterialExpressionSaturate, 800, -430)
    _link(r_gain, "", r_sat, "")

    heat_raw = GRAPH.create_material_expression(mat, unreal.MaterialExpressionMultiply, 940, -360)
    _link(warm_sat, "", heat_raw, "A")
    _link(r_sat, "", heat_raw, "B")

    heat_pow = GRAPH.create_material_expression(mat, unreal.MaterialExpressionPower, 1050, -360)
    heat_pow.set_editor_property("const_exponent", 2.1)
    _link(heat_raw, "", heat_pow, "Base")

    hdr_scale = GRAPH.create_material_expression(mat, unreal.MaterialExpressionMultiply, 1160, -360)
    hdr_scale.set_editor_property("const_b", fire_hdr_gain)
    _link(heat_pow, "", hdr_scale, "A")

    hdr_by_uv = GRAPH.create_material_expression(mat, unreal.MaterialExpressionMultiply, 1270, -320)
    _link(hdr_scale, "", hdr_by_uv, "A")
    _link(uv1_g, "", hdr_by_uv, "B")

    # Deep heavily saturated fiery orange-amber (ACES-safe -> rich molten gold-orange, NEVER pastel peach!)
    fire_col = GRAPH.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, 1270, -470)
    fire_col.set_editor_property("constant", unreal.LinearColor(1.0, 0.24, 0.015, 1.0))

    fire_add_rgb = GRAPH.create_material_expression(mat, unreal.MaterialExpressionMultiply, 1410, -380)
    _link(fire_col, "", fire_add_rgb, "A")
    _link(hdr_by_uv, "", fire_add_rgb, "B")

    vcol = GRAPH.create_material_expression(mat, unreal.MaterialExpressionVertexColor, 940, 80)

    tint_rgb = GRAPH.create_material_expression(mat, unreal.MaterialExpressionMultiply, 1160, -100)
    _link(lerp_rgb, "", tint_rgb, "A")
    _link(vcol, "", tint_rgb, "B")

    # Keep sculpted daylight smoke true-to-contrast (0.90x prevents ACES over-brightening into chalk/peach!)
    smoke_cal = GRAPH.create_material_expression(mat, unreal.MaterialExpressionMultiply, 1300, -100)
    smoke_cal.set_editor_property("const_b", 0.90)
    _link(tint_rgb, "", smoke_cal, "A")

    final_rgb = GRAPH.create_material_expression(mat, unreal.MaterialExpressionAdd, 1540, -160)
    _link(smoke_cal, "", final_rgb, "A")
    _link(fire_add_rgb, "", final_rgb, "B")

    final_a = GRAPH.create_material_expression(mat, unreal.MaterialExpressionMultiply, 1170, 140)
    _link(lerp_a, "", final_a, "A")
    _link(vcol, "A", final_a, "B")

    fade = GRAPH.create_material_expression(mat, unreal.MaterialExpressionDepthFade, 1440, 140)
    fade.set_editor_property("fade_distance_default", depth_fade_cm)
    _link(final_a, "", fade, "Opacity")

    _link_prop(final_rgb, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    _link_prop(fade, "", unreal.MaterialProperty.MP_OPACITY)

    GRAPH.recompile_material(mat)
    EDITOR.save_loaded_asset(mat, False)
    unreal.log(f"VFX_MAT_SAVED {mat.get_path_name()}")


def build_shockwave_material(tex: unreal.Texture2D) -> None:
    """Expanding supersonic ground shockwave dust/pressure ring material."""
    path = f"{FX_DEST}/M_ExplosionShockwave"
    if EDITOR.does_asset_exist(path):
        EDITOR.delete_asset(path)
    mat = TOOLS.create_asset("M_ExplosionShockwave", FX_DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    sample = GRAPH.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -420, -40)
    sample.set_editor_property("texture", tex)
    vcol = GRAPH.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -420, 180)

    mul_rgb = GRAPH.create_material_expression(mat, unreal.MaterialExpressionMultiply, -140, -40)
    _link(sample, "", mul_rgb, "A")
    _link(vcol, "", mul_rgb, "B")

    lift = GRAPH.create_material_expression(mat, unreal.MaterialExpressionMultiply, 40, -40)
    lift.set_editor_property("const_b", 1.02)
    _link(mul_rgb, "", lift, "A")

    mul_a = GRAPH.create_material_expression(mat, unreal.MaterialExpressionMultiply, -140, 180)
    _link(sample, "A", mul_a, "A")
    _link(vcol, "A", mul_a, "B")

    _link_prop(lift, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    _link_prop(mul_a, "", unreal.MaterialProperty.MP_OPACITY)
    GRAPH.recompile_material(mat)
    EDITOR.save_loaded_asset(mat, False)
    unreal.log(f"VFX_MAT_SAVED {mat.get_path_name()}")


def build_crater_material(tex: unreal.Texture2D) -> None:
    """Lit translucent persistent ground blast scorch/crater decal material."""
    path = f"{FX_DEST}/M_BlastCrater"
    if EDITOR.does_asset_exist(path):
        EDITOR.delete_asset(path)
    mat = TOOLS.create_asset("M_BlastCrater", FX_DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)

    sample = GRAPH.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -340, -40)
    sample.set_editor_property("texture", tex)
    rough = GRAPH.create_material_expression(mat, unreal.MaterialExpressionConstant, -180, 140)
    rough.set_editor_property("r", 0.96)
    spec = GRAPH.create_material_expression(mat, unreal.MaterialExpressionConstant, -180, 220)
    spec.set_editor_property("r", 0.04)

    _link_prop(sample, "", unreal.MaterialProperty.MP_BASE_COLOR)
    _link_prop(sample, "A", unreal.MaterialProperty.MP_OPACITY)
    _link_prop(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    _link_prop(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    GRAPH.recompile_material(mat)
    EDITOR.save_loaded_asset(mat, False)
    unreal.log(f"VFX_MAT_SAVED {mat.get_path_name()}")


def main() -> None:
    if not EDITOR.does_directory_exist(FX_DEST):
        EDITOR.make_directory(FX_DEST)
    tex_fire = import_texture("T_Explosion_Fireball_6x6.png", "T_Explosion_Fireball_6x6", srgb=True)
    tex_dirt = import_texture("T_Explosion_DirtPlume_6x6.png", "T_Explosion_DirtPlume_6x6", srgb=True)
    tex_shock = import_texture("T_Explosion_ShockRing.png", "T_Explosion_ShockRing", srgb=True)
    tex_crater = import_texture("T_Explosion_Crater.png", "T_Explosion_Crater", srgb=True)

    build_flipbook_material("M_ExplosionFlipbook", tex_fire, fire_hdr_gain=3.2, depth_fade_cm=34.0)
    build_flipbook_material("M_ExplosionDirtFlipbook", tex_dirt, fire_hdr_gain=2.0, depth_fade_cm=28.0)
    build_shockwave_material(tex_shock)
    build_crater_material(tex_crater)
    EDITOR.save_directory(FX_DEST, only_if_is_dirty=False, recursive=True)
    unreal.log("RIVERFRONT_EXPLOSION_VFX_IMPORT_COMPLETE")


if __name__ == "__main__":
    main()
