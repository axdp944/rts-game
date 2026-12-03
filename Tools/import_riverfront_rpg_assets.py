"""Import split RPG tube/rocket meshes and create high-resolution RPG impact/flame materials.

Run with:
  UnrealEditor-Cmd.exe ModernCombatRTS.uproject -run=pythonscript -script=Tools/import_riverfront_rpg_assets.py
"""

from pathlib import Path
import unreal

ROOT = Path(unreal.Paths.project_dir()).resolve()
OPFOR_SOURCE = ROOT / "SourceAssets/Riverfront/TalibanInfantry/Squad"
OPFOR_DEST = "/Game/Riverfront/Infantry/OPFOR"
FX_DEST = "/Game/Riverfront/Effects"
EDITOR = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
GRAPH = unreal.MaterialEditingLibrary


def import_static_mesh(path: Path, dest_dir: str) -> None:
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    pipeline.common_meshes_properties.recompute_normals = False
    pipeline.mesh_pipeline.create_physics_asset = False
    pipeline.mesh_pipeline.combine_static_meshes_behavior = unreal.InterchangeCombineStaticMeshesBehavior.ALL
    stack = unreal.InterchangePipelineStackOverride()
    stack.override_pipelines = [unreal.SoftObjectPath(pipeline.get_path_name())]
    task = unreal.AssetImportTask()
    task.filename = str(path)
    task.destination_path = dest_dir
    task.destination_name = path.stem
    task.automated = True
    task.replace_existing = True
    task.options = stack
    TOOLS.import_asset_tasks([task])
    matches = [obj for obj in task.get_objects() if isinstance(obj, unreal.StaticMesh)]
    if len(matches) != 1:
        raise RuntimeError(f"{path}: expected 1 StaticMesh, got {task.get_objects()}")
    mesh = matches[0]
    target = f"{dest_dir}/{path.stem}"
    if mesh.get_path_name().split(".")[0] != target:
        if EDITOR.does_asset_exist(target):
            EDITOR.delete_asset(target)
        if not EDITOR.rename_loaded_asset(mesh, target):
            raise RuntimeError(f"Could not rename {mesh} to {target}")
    for slot in mesh.get_editor_property("static_materials"):
        surface = slot.get_editor_property("material_interface")
        if surface and not surface.get_editor_property("used_with_nanite"):
            surface.set_editor_property("used_with_nanite", True)
            GRAPH.recompile_material(surface)
    EDITOR.save_loaded_asset(mesh, False)
    unreal.log(f"RPG_MESH_IMPORTED {mesh.get_path_name()} bounds={mesh.get_bounds()}")


def build_rpg_impact_material() -> None:
    """Import baked 1024x1024 RGBA atlas and wire clean TextureSample * VertexColor material."""
    if not EDITOR.does_directory_exist(FX_DEST):
        EDITOR.make_directory(FX_DEST)

    atlas_src = ROOT / "Intermediate/RiverfrontSources/Effects/T_RPGExplosionAtlas.png"
    if not atlas_src.is_file():
        raise FileNotFoundError(f"Missing atlas: {atlas_src}")
    tex_task = unreal.AssetImportTask()
    tex_task.filename = str(atlas_src)
    tex_task.destination_path = FX_DEST
    tex_task.destination_name = "T_RPGExplosionAtlas"
    tex_task.automated = True
    tex_task.replace_existing = True
    tex_task.save = True
    TOOLS.import_asset_tasks([tex_task])
    atlas_tex = EDITOR.load_asset(f"{FX_DEST}/T_RPGExplosionAtlas")
    if not atlas_tex:
        raise RuntimeError("Could not load T_RPGExplosionAtlas")
    atlas_tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    atlas_tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    atlas_tex.set_editor_property("never_stream", True)
    EDITOR.save_loaded_asset(atlas_tex, False)

    path = f"{FX_DEST}/M_RPGImpact"
    if EDITOR.does_asset_exist(path):
        EDITOR.delete_asset(path)
    mat = TOOLS.create_asset("M_RPGImpact", FX_DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    tex_sample = GRAPH.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -520, -40)
    tex_sample.set_editor_property("texture", atlas_tex)
    vcol = GRAPH.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -520, 180)
    mul_rgb = GRAPH.create_material_expression(mat, unreal.MaterialExpressionMultiply, -240, -10)
    mul_a = GRAPH.create_material_expression(mat, unreal.MaterialExpressionMultiply, -240, 210)

    # True HDR Emissive boost from UV1.y (0.0 = natural daylight smoke -> 1x; 0.55 = fireball -> 6.5x; 1.0 = hot sparks -> 11x)
    uv1 = GRAPH.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -640, -240)
    uv1.set_editor_property("coordinate_index", 1)
    uv1_g = GRAPH.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -460, -240)
    uv1_g.set_editor_property("r", False)
    uv1_g.set_editor_property("g", True)
    uv1_g.set_editor_property("b", False)
    uv1_g.set_editor_property("a", False)
    boost_mul = GRAPH.create_material_expression(mat, unreal.MaterialExpressionMultiply, -280, -240)
    boost_mul.set_editor_property("const_b", 10.0)
    boost_add = GRAPH.create_material_expression(mat, unreal.MaterialExpressionAdd, -120, -240)
    boost_add.set_editor_property("const_b", 1.0)
    hdr_rgb = GRAPH.create_material_expression(mat, unreal.MaterialExpressionMultiply, 40, -40)

    fade = GRAPH.create_material_expression(mat, unreal.MaterialExpressionDepthFade, 40, 210)
    fade.set_editor_property("fade_distance_default", 14.0)

    links = [
        ("tex->mul_rgb.A", GRAPH.connect_material_expressions(tex_sample, "", mul_rgb, "A")),
        ("vcol->mul_rgb.B", GRAPH.connect_material_expressions(vcol, "", mul_rgb, "B")),
        ("uv1->uv1_g", GRAPH.connect_material_expressions(uv1, "", uv1_g, "")),
        ("uv1_g->boost_mul.A", GRAPH.connect_material_expressions(uv1_g, "", boost_mul, "A")),
        ("boost_mul->boost_add.A", GRAPH.connect_material_expressions(boost_mul, "", boost_add, "A")),
        ("mul_rgb->hdr_rgb.A", GRAPH.connect_material_expressions(mul_rgb, "", hdr_rgb, "A")),
        ("boost_add->hdr_rgb.B", GRAPH.connect_material_expressions(boost_add, "", hdr_rgb, "B")),
        ("tex.A->mul_a.A", GRAPH.connect_material_expressions(tex_sample, "A", mul_a, "A")),
        ("vcol.A->mul_a.B", GRAPH.connect_material_expressions(vcol, "A", mul_a, "B")),
        ("mul_a->fade.Opacity", GRAPH.connect_material_expressions(mul_a, "", fade, "Opacity")),
        ("hdr_rgb->Emissive", GRAPH.connect_material_property(hdr_rgb, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)),
        ("fade->Opacity", GRAPH.connect_material_property(fade, "", unreal.MaterialProperty.MP_OPACITY)),
    ]
    failed = [name for name, ok in links if not ok]
    if failed:
        raise RuntimeError(f"Failed material connections: {failed}")
    GRAPH.recompile_material(mat)
    EDITOR.save_loaded_asset(mat, False)
    unreal.log("RPG_IMPACT_MATERIAL_SAVED " + mat.get_path_name())


def build_rpg_flame_material() -> None:
    """Build bright additive glowing rocket motor exhaust flame material."""
    path = f"{FX_DEST}/M_RPGFlame"
    if EDITOR.does_asset_exist(path):
        return
    mat = TOOLS.create_asset("M_RPGFlame", FX_DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    col = GRAPH.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -240, 0)
    col.set_editor_property("constant", unreal.LinearColor(4.5, 2.3, 0.55, 1.0))
    op = GRAPH.create_material_expression(mat, unreal.MaterialExpressionConstant, -240, 160)
    op.set_editor_property("r", 0.92)
    GRAPH.connect_material_property(col, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    GRAPH.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY)
    GRAPH.recompile_material(mat)
    EDITOR.save_loaded_asset(mat, False)
    unreal.log("RPG_FLAME_MATERIAL_SAVED " + mat.get_path_name())


def main() -> None:
    for name in ("SM_OPFOR_RPGTube", "SM_OPFOR_RPGRocket"):
        import_static_mesh(OPFOR_SOURCE / f"{name}.glb", OPFOR_DEST)
    build_rpg_impact_material()
    build_rpg_flame_material()
    EDITOR.save_directory(OPFOR_DEST, only_if_is_dirty=False, recursive=True)
    EDITOR.save_directory(FX_DEST, only_if_is_dirty=False, recursive=True)
    unreal.log("RPG assets and HD materials import complete.")


if __name__ == "__main__":
    main()
