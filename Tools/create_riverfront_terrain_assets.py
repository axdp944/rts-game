"""Create all upgraded Unreal Engine 5.8 PBR terrain assets for NaturalValley:

  1. Import T_Valley_SplatMasks.png, T_Water_Normal.png, T_Water_Foam.png, SM_HeavyCrater_Rim.glb (Nanite)
  2. Import 6x4 = 24 real 4K CC0 photogrammetry PBR textures from Poly Haven into /Game/Riverfront/Terrain/Photogrammetry/
  3. Import 16 scanned 3D GLTF nature models from Poly Haven into /Game/Riverfront/Terrain/Foliage/ with Nanite enabled
     and write SourceAssets/Riverfront/Terrain/imported_meshes.json
  4. Physical Materials (PM_Dirt, PM_Sand, PM_Mud, PM_Grass, PM_Rock, PM_GravelRoad)
  5. Runtime Virtual Textures (RVT_Terrain_Material, RVT_Terrain_Height)
  6. MaterialParameterCollection (MPC_BiomeTerrain with CraterBurn0..15 + live biome tints)
  7. LandscapeGrassType (LGT_ValleyGrass using scanned grass_medium_01 when imported)
  8. M_Riverfront_Landscape_Master (6 real 4K PBR layers w/ SSM_Wrap_WorldGroupSettings shared samplers,
     Height-Lerp transitions, distance-faded parallax relief, AO + Roughness + Normal maps,
     wet riverbank mud band, road dual tire ruts, RVT output, PhysMat output, Grass output, CraterBurn0..7)
  9. Biome Material Instances (MI_Terrain_TemperateValley, MI_Terrain_AfghanArid)
 10. M_Riverfront_SLW (Single Layer Water w/ translucent shallow edges fading to murky river depth)
 11. M_TerrainRock_RVT + MI_HeavyCrater_RVT (4K scanned dirt_aerial_02 + RVT skirt blend)
 12. M_Crater_RVT_POM (World-pos-seeded irregular jagged blast crater w/ ejecta streaks & analytical MP_NORMAL!)
 13. PCG_BiomeNature
"""

from __future__ import annotations

import json
from pathlib import Path
import unreal

ROOT = Path(unreal.Paths.project_dir()).resolve()
SRC = ROOT / "SourceAssets/Riverfront/Terrain"
PHOTO_TEX = SRC / "Photogrammetry/Textures4K"
PHOTO_MOD = SRC / "Photogrammetry/Models2K"
DEST = "/Game/Riverfront/Terrain"
TEX_DEST = f"{DEST}/Photogrammetry"
FOL_DEST = f"{DEST}/Foliage"
PHYS_DEST = f"{DEST}/PhysMats"

EDITOR = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
GRAPH = unreal.MaterialEditingLibrary

TEX_IDS = [
    "aerial_grass_rock",
    "dirt_aerial_02",
    "cliff_side",
    "gravel_road",
    "brown_mud_rocks_01",
    "coast_sand_rocks_02",
]

MODEL_IDS = [
    "pine_tree_01",
    "fir_tree_01",
    "pine_sapling_medium",
    "island_tree_01",
    "island_tree_02",
    "shrub_01",
    "shrub_03",
    "wild_rooibos_bush",
    "grass_medium_01",
    "grass_bermuda_01",
    "fern_02",
    "boulder_01",
    "namaqualand_boulder_02",
    "coast_rocks_01",
    "dry_branches_medium_01",
    "dead_tree_trunk",
]


def ensure_dir(path: str) -> None:
    if not EDITOR.does_directory_exist(path):
        EDITOR.make_directory(path)


def get_or_create_asset(name: str, folder: str, asset_class, factory):
    path = f"{folder}/{name}"
    if EDITOR.does_asset_exist(path):
        return EDITOR.load_asset(path)
    return TOOLS.create_asset(name, folder, asset_class, factory)


def make_scalar(mat, name: str, val: float, x: int, y: int):
    node = GRAPH.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", float(val))
    return node


def make_tex_param(mat, name: str, tex_path: str, x: int, y: int, sampler_type=None, shared_wrap: bool = False):
    node = GRAPH.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
    node.set_editor_property("parameter_name", name)
    tex = EDITOR.load_asset(tex_path)
    if tex is not None:
        node.set_editor_property("texture", tex)
    if sampler_type is not None:
        node.set_editor_property("sampler_type", sampler_type)
    if shared_wrap:
        node.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
    return node


def make_mask(mat, r: bool, g: bool, b: bool, a: bool, x: int, y: int):
    node = GRAPH.create_material_expression(mat, unreal.MaterialExpressionComponentMask, x, y)
    node.set_editor_property("r", bool(r))
    node.set_editor_property("g", bool(g))
    node.set_editor_property("b", bool(b))
    node.set_editor_property("a", bool(a))
    return node


def make_custom(mat, desc: str, inputs: list[str], code: str, out_type, x: int, y: int):
    node = GRAPH.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    pins = []
    for name in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    node.set_editor_property("inputs", pins)
    node.set_editor_property("output_type", out_type)
    node.set_editor_property("description", desc)
    node.set_editor_property("code", code)
    return node


def import_tex(file_path: Path, dest_folder: str, name: str, srgb: bool, comp, wrap: bool = True):
    ensure_dir(dest_folder)
    task = unreal.AssetImportTask()
    task.filename = str(file_path)
    task.destination_path = dest_folder
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = True
    TOOLS.import_asset_tasks([task])
    tex = EDITOR.load_asset(f"{dest_folder}/{name}")
    if tex is None:
        raise RuntimeError(f"Failed to import texture {file_path}")
    tex.set_editor_property("srgb", bool(srgb))
    tex.set_editor_property("compression_settings", comp)
    addr = unreal.TextureAddress.TA_WRAP if wrap else unreal.TextureAddress.TA_CLAMP
    tex.set_editor_property("address_x", addr)
    tex.set_editor_property("address_y", addr)
    EDITOR.save_loaded_asset(tex, False)
    return tex


def import_core_textures() -> unreal.Texture2D:
    splat = import_tex(SRC / "T_Valley_SplatMasks.png", DEST, "T_Valley_SplatMasks", False, unreal.TextureCompressionSettings.TC_MASKS, wrap=False)
    import_tex(SRC / "T_Valley_RoadDetail.png", DEST, "T_Valley_RoadDetail", False, unreal.TextureCompressionSettings.TC_MASKS, wrap=False)
    import_tex(SRC / "T_Valley_WaterDepth.png", DEST, "T_Valley_WaterDepth", False, unreal.TextureCompressionSettings.TC_GRAYSCALE, wrap=False)
    import_tex(SRC / "T_Water_Normal.png", DEST, "T_Water_Normal", False, unreal.TextureCompressionSettings.TC_NORMALMAP, wrap=True)
    import_tex(SRC / "T_Water_Foam.png", DEST, "T_Water_Foam", False, unreal.TextureCompressionSettings.TC_DEFAULT, wrap=True)
    unreal.log("TERRAIN_CORE_TEX_OK splat + road detail + water depth/normal/foam")
    return splat


def import_photogrammetry_textures() -> dict[str, dict[str, str]]:
    ensure_dir(TEX_DEST)
    mapping: dict[str, dict[str, str]] = {}
    for aid in TEX_IDS:
        mapping[aid] = {}
        for map_key, srgb, comp in (
            ("Diffuse", True, unreal.TextureCompressionSettings.TC_DEFAULT),
            ("nor_dx", False, unreal.TextureCompressionSettings.TC_NORMALMAP),
            ("arm", False, unreal.TextureCompressionSettings.TC_MASKS),
            ("Displacement", False, unreal.TextureCompressionSettings.TC_GRAYSCALE),
        ):
            matches = sorted(PHOTO_TEX.glob(f"{aid}_{map_key}_*.*"))
            if not matches:
                raise FileNotFoundError(f"Missing 4K scan {aid} {map_key} in {PHOTO_TEX}")
            src_file = matches[0]
            asset_name = f"T_{aid}_{map_key}"
            asset_path = f"{TEX_DEST}/{asset_name}"
            if not EDITOR.does_asset_exist(asset_path):
                import_tex(src_file, TEX_DEST, asset_name, srgb, comp, wrap=True)
            else:
                # Re-ensure critical compression/srgb settings only when needed
                tex = EDITOR.load_asset(asset_path)
                if tex.get_editor_property("srgb") != bool(srgb) or tex.get_editor_property("compression_settings") != comp:
                    tex.set_editor_property("srgb", bool(srgb))
                    tex.set_editor_property("compression_settings", comp)
                    EDITOR.save_loaded_asset(tex, False)
            mapping[aid][map_key] = asset_path
        unreal.log(f"PHOTO_TEX_OK {aid}")
    return mapping


def _fix_material_for_nanite_foliage(mat: unreal.Material, is_foliage: bool) -> None:
    if not isinstance(mat, unreal.Material):
        return
    if not mat.get_path_name().startswith("/Game/"):
        return
    changed = False
    for prop, val in (
        ("used_with_nanite", True),
        ("used_with_instanced_static_meshes", True),
    ):
        if mat.get_editor_property(prop) != val:
            mat.set_editor_property(prop, val)
            changed = True
    if is_foliage:
        try:
            bm = mat.get_editor_property("blend_mode")
            if bm == unreal.BlendMode.BLEND_TRANSLUCENT:
                mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
                bm = unreal.BlendMode.BLEND_MASKED
                changed = True
            if bm == unreal.BlendMode.BLEND_MASKED:
                if not mat.get_editor_property("two_sided"):
                    mat.set_editor_property("two_sided", True)
                    changed = True
                if abs(float(mat.get_editor_property("opacity_mask_clip_value")) - 0.35) > 0.01:
                    mat.set_editor_property("opacity_mask_clip_value", 0.35)
                    changed = True
        except Exception:
            pass
    if changed:
        GRAPH.recompile_material(mat)
        EDITOR.save_loaded_asset(mat, False)


def import_photogrammetry_models() -> dict[str, dict]:
    ensure_dir(FOL_DEST)
    prepared_dir = PHOTO_MOD.parent / "Prepared"
    prepared_manifest_path = prepared_dir / "prepared_manifest.json"
    prepared_manifest: dict = {}
    if prepared_manifest_path.is_file():
        prepared_manifest = json.loads(prepared_manifest_path.read_text(encoding="utf-8"))
        unreal.log(f"PHOTO_PREPARED_MANIFEST count={len(prepared_manifest)}")

    results: dict[str, dict] = {}
    foliage_ids = {
        "pine_tree_01", "fir_tree_01", "pine_sapling_medium",
        "island_tree_01", "island_tree_02",
        "shrub_01", "shrub_03", "wild_rooibos_bush",
        "grass_medium_01", "grass_bermuda_01", "fern_02",
    }

    for aid in MODEL_IDS:
        model_folder = f"{FOL_DEST}/{aid}"
        ensure_dir(model_folder)

        # Reuse existing imported StaticMesh if already present
        existing_assets = EDITOR.list_assets(model_folder, recursive=True)
        meshes = [p for p in existing_assets if isinstance(EDITOR.load_asset(p), unreal.StaticMesh)]

        if not meshes:
            src_file = None
            if aid in prepared_manifest:
                cand = ROOT / prepared_manifest[aid]["prepared_gltf"]
                if cand.is_file():
                    src_file = cand
            if src_file is None:
                src_dir = PHOTO_MOD / aid
                gltfs = sorted(src_dir.glob("*.gltf")) + sorted(src_dir.glob("*.glb"))
                if gltfs:
                    src_file = gltfs[0]
            if src_file is None:
                unreal.log_warning(f"PHOTO_MOD_MISSING {aid}")
                continue
            pipeline = unreal.InterchangeGenericAssetsPipeline()
            pipeline.common_meshes_properties.recompute_normals = False
            pipeline.mesh_pipeline.create_physics_asset = False
            pipeline.mesh_pipeline.combine_static_meshes_behavior = unreal.InterchangeCombineStaticMeshesBehavior.ALL
            stack = unreal.InterchangePipelineStackOverride()
            stack.override_pipelines = [unreal.SoftObjectPath(pipeline.get_path_name())]

            task = unreal.AssetImportTask()
            task.filename = str(src_file)
            task.destination_path = model_folder
            task.automated = True
            task.replace_existing = True
            task.save = True
            task.options = stack
            try:
                TOOLS.import_asset_tasks([task])
            except Exception as exc:
                unreal.log_warning(f"PHOTO_MOD_IMPORT_FAIL {aid}: {exc}")
                continue
            existing_assets = EDITOR.list_assets(model_folder, recursive=True)
            meshes = [p for p in existing_assets if isinstance(EDITOR.load_asset(p), unreal.StaticMesh)]

        if not meshes:
            unreal.log_warning(f"PHOTO_MOD_NO_MESH {aid}")
            continue

        # Pick largest-bounds mesh in folder as primary
        primary_sm = None
        primary_path = ""
        best_vol = -1.0
        for p in meshes:
            obj = EDITOR.load_asset(p)
            if isinstance(obj, unreal.StaticMesh):
                ext = obj.get_bounds().box_extent
                vol = float(ext.x * ext.y * ext.z + 1e-3)
                if vol > best_vol:
                    best_vol = vol
                    primary_sm = obj
                    primary_path = obj.get_path_name()

        if primary_sm is None:
            continue

        # Enable Nanite
        try:
            ns = primary_sm.get_editor_property("nanite_settings")
            ns.enabled = True
            primary_sm.set_editor_property("nanite_settings", ns)
            EDITOR.save_loaded_asset(primary_sm, False)
        except Exception as exc:
            unreal.log_warning(f"PHOTO_MOD_NANITE_WARN {aid}: {exc}")

        for p in existing_assets:
            obj = EDITOR.load_asset(p)
            if isinstance(obj, unreal.Material):
                _fix_material_for_nanite_foliage(obj, aid in foliage_ids)
            elif isinstance(obj, unreal.MaterialInstanceConstant):
                parent = obj.get_editor_property("parent")
                if isinstance(parent, unreal.Material):
                    _fix_material_for_nanite_foliage(parent, aid in foliage_ids)
                if aid == "wild_rooibos_bush" and obj.get_path_name().startswith("/Game/"):
                    for pname in ("BaseColorFactor", "Color"):
                        try:
                            GRAPH.set_material_instance_vector_parameter_value(obj, pname, unreal.LinearColor(1.8, 2.2, 1.5, 1.0))
                            GRAPH.update_material_instance(obj)
                            EDITOR.save_loaded_asset(obj, False)
                            unreal.log(f"PHOTO_ROOIBOS_LIFT {obj.get_name()} {pname}")
                            break
                        except Exception:
                            pass

        b = primary_sm.get_bounds()
        results[aid] = {
            "path": primary_path,
            "extent_cm": [round(float(b.box_extent.x), 1), round(float(b.box_extent.y), 1), round(float(b.box_extent.z), 1)],
            "origin_cm": [round(float(b.origin.x), 1), round(float(b.origin.y), 1), round(float(b.origin.z), 1)],
        }
        unreal.log(f"PHOTO_MOD_OK {aid} -> {primary_path} ext={results[aid]['extent_cm']}")

    (SRC / "imported_meshes.json").write_text(json.dumps(results, indent=2), encoding="utf-8")
    unreal.log(f"PHOTO_MODELS_TOTAL count={len(results)}")
    return results


def import_heavy_crater_mesh() -> unreal.StaticMesh:
    glb_path = SRC / "SM_HeavyCrater_Rim.glb"
    if not glb_path.is_file():
        raise FileNotFoundError(f"Missing {glb_path}")
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    pipeline.common_meshes_properties.recompute_normals = False
    pipeline.mesh_pipeline.create_physics_asset = False
    pipeline.mesh_pipeline.combine_static_meshes_behavior = unreal.InterchangeCombineStaticMeshesBehavior.ALL
    stack = unreal.InterchangePipelineStackOverride()
    stack.override_pipelines = [unreal.SoftObjectPath(pipeline.get_path_name())]

    task = unreal.AssetImportTask()
    task.filename = str(glb_path)
    task.destination_path = DEST
    task.destination_name = "SM_HeavyCrater_Rim"
    task.automated = True
    task.replace_existing = True
    task.save = True
    task.options = stack
    TOOLS.import_asset_tasks([task])

    sm = EDITOR.load_asset(f"{DEST}/SM_HeavyCrater_Rim")
    if sm is None:
        sm = EDITOR.load_asset(f"{DEST}/SM_HeavyCrater_Rim/SM_HeavyCrater_Rim")
    if sm is None:
        raise RuntimeError("Failed to locate imported SM_HeavyCrater_Rim")
    ns = sm.get_editor_property("nanite_settings")
    ns.enabled = True
    sm.set_editor_property("nanite_settings", ns)
    EDITOR.save_loaded_asset(sm, False)
    unreal.log(f"TERRAIN_ASSET_OK {sm.get_path_name()}")
    return sm


def create_phys_mats() -> dict[str, unreal.PhysicalMaterial]:
    ensure_dir(PHYS_DEST)
    specs = {
        "PM_Dirt": (0.78, 0.08),
        "PM_Sand": (0.66, 0.04),
        "PM_Mud": (0.48, 0.02),
        "PM_Grass": (0.74, 0.06),
        "PM_Rock": (0.86, 0.14),
        "PM_GravelRoad": (0.72, 0.10),
    }
    out: dict[str, unreal.PhysicalMaterial] = {}
    for name, (friction, restit) in specs.items():
        pm = get_or_create_asset(name, PHYS_DEST, unreal.PhysicalMaterial, unreal.PhysicalMaterialFactoryNew())
        pm.set_editor_property("friction", friction)
        pm.set_editor_property("restitution", restit)
        EDITOR.save_loaded_asset(pm, False)
        out[name] = pm
    unreal.log(f"TERRAIN_PHYS_MATS_OK count={len(out)}")
    return out


def create_rvts() -> tuple[unreal.RuntimeVirtualTexture, unreal.RuntimeVirtualTexture]:
    rvt_mat = get_or_create_asset(
        "RVT_Terrain_Material", DEST, unreal.RuntimeVirtualTexture, unreal.RuntimeVirtualTextureFactory()
    )
    rvt_mat.set_editor_property("material_type", unreal.RuntimeVirtualTextureMaterialType.BASE_COLOR_NORMAL_ROUGHNESS)
    rvt_mat.set_editor_property("tile_size", 256)
    rvt_mat.set_editor_property("tile_border_size", 4)
    rvt_mat.set_editor_property("tile_count", 64)
    EDITOR.save_loaded_asset(rvt_mat, False)

    rvt_h = get_or_create_asset(
        "RVT_Terrain_Height", DEST, unreal.RuntimeVirtualTexture, unreal.RuntimeVirtualTextureFactory()
    )
    rvt_h.set_editor_property("material_type", unreal.RuntimeVirtualTextureMaterialType.WORLD_HEIGHT)
    rvt_h.set_editor_property("tile_size", 256)
    rvt_h.set_editor_property("tile_border_size", 4)
    rvt_h.set_editor_property("tile_count", 64)
    EDITOR.save_loaded_asset(rvt_h, False)
    unreal.log("TERRAIN_RVT_OK RVT_Terrain_Material + RVT_Terrain_Height")
    return rvt_mat, rvt_h


def create_mpc() -> unreal.MaterialParameterCollection:
    mpc = get_or_create_asset(
        "MPC_BiomeTerrain", DEST, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew()
    )
    scalars = []
    for name, val in (
        ("RockSlopeMin", 0.78),
        ("RockSlopeMax", 0.91),
        ("MacroVariation", 0.28),
        ("BiomeGrassStrength", 1.18),
        ("CraterBurnCount", 0.0),
    ):
        sp = unreal.CollectionScalarParameter()
        sp.set_editor_property("parameter_name", name)
        sp.set_editor_property("default_value", val)
        scalars.append(sp)
    mpc.set_editor_property("scalar_parameters", scalars)

    vectors = []
    for name, col in (
        ("GrassTint", (0.36, 0.78, 0.56, 1.0)),
        ("DirtTint", (0.62, 0.62, 0.58, 1.0)),
        ("SandTint", (0.76, 0.76, 0.72, 1.0)),
        ("RockTint", (0.48, 0.54, 0.62, 1.0)),
        ("RoadTint", (0.58, 0.68, 0.76, 1.0)),
    ):
        vp = unreal.CollectionVectorParameter()
        vp.set_editor_property("parameter_name", name)
        vp.set_editor_property("default_value", unreal.LinearColor(*col))
        vectors.append(vp)

    for idx in range(16):
        vp = unreal.CollectionVectorParameter()
        vp.set_editor_property("parameter_name", f"CraterBurn{idx}")
        vp.set_editor_property("default_value", unreal.LinearColor(0.0, 0.0, 0.0, 0.0))
        vectors.append(vp)
    mpc.set_editor_property("vector_parameters", vectors)
    EDITOR.save_loaded_asset(mpc, False)
    unreal.log("TERRAIN_MPC_OK MPC_BiomeTerrain")
    return mpc


def create_grass_type(imported_models: dict[str, dict]) -> unreal.LandscapeGrassType:
    lgt = get_or_create_asset(
        "LGT_ValleyGrass", DEST, unreal.LandscapeGrassType, unreal.LandscapeGrassTypeFactory()
    )

    specs = [
        # (key, fallback, density, sx_min, sx_max, sz_min, sz_max, start_cull_cm, end_cull_cm)
        ("grass_medium_01", "/Game/Riverfront/Terrain/Foliage/grass_medium_01/grass_medium_01_prepared", 860.0, 1.10, 2.00, 0.78, 1.48, 5200, 9600),
        ("grass_bermuda_01", "/Game/Riverfront/Terrain/Foliage/grass_bermuda_01/grass_bermuda_01_prepared", 800.0, 1.80, 3.30, 0.88, 1.68, 4800, 8800),
        ("shrub_03", "/Game/Riverfront/Terrain/Foliage/shrub_03/shrub_03_prepared", 85.0, 0.65, 1.25, 0.30, 0.58, 4800, 8800),
        ("boulder_01", "/Game/Riverfront/Terrain/Foliage/boulder_01/boulder_01_prepared", 75.0, 0.04, 0.11, 0.025, 0.06, 3000, 5800),
        ("dry_branches_medium_01", "/Game/Riverfront/Terrain/Foliage/dry_branches_medium_01/dry_branches_medium_01_prepared", 34.0, 0.24, 0.50, 0.24, 0.50, 3000, 5800),
    ]

    varieties = []
    shadow_flags_applied: list[str] = []
    for key, fallback, density, sx0, sx1, sz0, sz1, scull, ecull in specs:
        mesh_path = imported_models.get(key, {}).get("path", fallback)
        mesh = EDITOR.load_asset(mesh_path)
        if mesh is None:
            unreal.log_warning(f"TERRAIN_GRASS_MISSING {key} ({mesh_path})")
            continue
        v = unreal.GrassVariety()
        v.set_editor_property("grass_mesh", mesh)
        v.set_editor_property("grass_density", unreal.PerPlatformFloat(default=float(density)))
        v.set_editor_property("use_grid", True)
        v.set_editor_property("placement_jitter", 0.96)
        v.set_editor_property("start_cull_distance", unreal.PerPlatformInt(default=int(scull)))
        v.set_editor_property("end_cull_distance", unreal.PerPlatformInt(default=int(ecull)))
        v.set_editor_property("min_lod", 0)
        v.set_editor_property("random_rotation", True)
        v.set_editor_property("align_to_surface", True)
        v.set_editor_property("use_landscape_lightmap", False)
        v.set_editor_property("scaling", unreal.GrassScaling.LOCK_XY)
        v.set_editor_property("scale_x", unreal.FloatInterval(min=sx0, max=sx1))
        v.set_editor_property("scale_y", unreal.FloatInterval(min=sx0, max=sx1))
        v.set_editor_property("scale_z", unreal.FloatInterval(min=sz0, max=sz1))
        for flag in ("cast_dynamic_shadow", "cast_contact_shadow", "affect_distance_field_lighting", "receives_decals"):
            try:
                v.set_editor_property(flag, False)
                if flag not in shadow_flags_applied:
                    shadow_flags_applied.append(flag)
            except Exception:
                pass
        varieties.append(v)

    lgt.set_editor_property("grass_varieties", varieties)
    EDITOR.save_loaded_asset(lgt, False)
    unreal.log(f"TERRAIN_GRASS_TYPE_OK LGT_ValleyGrass varieties={len(varieties)} disabled_flags={shadow_flags_applied}")
    return lgt


def build_landscape_master(
    photo_tex: dict[str, dict[str, str]],
    phys_mats: dict[str, unreal.PhysicalMaterial],
    mpc: unreal.MaterialParameterCollection,
    lgt: unreal.LandscapeGrassType,
) -> unreal.Material:
    path = f"{DEST}/M_Riverfront_Landscape_Master"
    if EDITOR.does_asset_exist(path):
        EDITOR.delete_asset(path)
    mat = TOOLS.create_asset("M_Riverfront_Landscape_Master", DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("used_with_nanite", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)

    world_pos = GRAPH.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1600, -100)
    vertex_norm = GRAPH.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -1600, 40)
    pixel_depth = GRAPH.create_material_expression(mat, unreal.MaterialExpressionPixelDepth, -1600, 160)
    cam_vec = GRAPH.create_material_expression(mat, unreal.MaterialExpressionCameraVectorWS, -1600, 280)

    # Splat mask projection across 1008m x 1008m centered at (0,0)
    half_ext = make_scalar(mat, "LandscapeHalfExtentCm", 50400.0, -1600, 990)
    splat_uv = make_custom(
        mat, "Landscape Splat UV (-504..+504 m -> 0..1)",
        ["WorldPos", "HalfExtentCm"],
        "return saturate((WorldPos.xy + HalfExtentCm) / (HalfExtentCm * 2.0));",
        unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1380, 960,
    )
    t_splat = make_tex_param(mat, "SplatMasks", f"{DEST}/T_Valley_SplatMasks", -1140, 960, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, shared_wrap=False)
    t_road_det = make_tex_param(mat, "RoadDetailMap", f"{DEST}/T_Valley_RoadDetail", -1140, 1140, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, shared_wrap=False)
    GRAPH.connect_material_expressions(world_pos, "", splat_uv, "WorldPos")
    GRAPH.connect_material_expressions(half_ext, "", splat_uv, "HalfExtentCm")
    GRAPH.connect_material_expressions(splat_uv, "", t_splat, "UVs")
    GRAPH.connect_material_expressions(splat_uv, "", t_road_det, "UVs")

    # Near (4.5m), rotated macro (42m, 37deg), cliff (9.0m), road gravel (2.8m), micro grain (1.4m)
    uv_near = make_custom(mat, "Near UV (4.5m)", ["WorldPos"], "return WorldPos.xy / 450.0;", unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1600, -520)
    uv_mid = make_custom(mat, "Macro Rotated UV (42m, 37deg)", ["WorldPos"],
        "float2 p = WorldPos.xy / 4200.0; float c = 0.7986; float s = 0.6018; return float2(c*p.x - s*p.y, s*p.x + c*p.y);",
        unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1600, -380)
    uv_cliff = make_custom(mat, "Cliff UV (9m)", ["WorldPos"], "return WorldPos.xy / 900.0;", unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1600, -240)
    uv_road = make_custom(mat, "Road Gravel UV (2.8m)", ["WorldPos"], "return WorldPos.xy / 280.0;", unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1600, -100)
    uv_micro = make_custom(mat, "Micro Grain UV (1.4m)", ["WorldPos"], "return WorldPos.xy / 140.0;", unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1600, 40)
    GRAPH.connect_material_expressions(world_pos, "", uv_near, "WorldPos")
    GRAPH.connect_material_expressions(world_pos, "", uv_mid, "WorldPos")
    GRAPH.connect_material_expressions(world_pos, "", uv_cliff, "WorldPos")
    GRAPH.connect_material_expressions(world_pos, "", uv_road, "WorldPos")
    GRAPH.connect_material_expressions(world_pos, "", uv_micro, "WorldPos")
    t_micro_n = make_tex_param(mat, "MicroDetailNormal", photo_tex["gravel_road"]["nor_dx"], -860, 1440, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, shared_wrap=True)
    GRAPH.connect_material_expressions(uv_micro, "", t_micro_n, "UVs")

    # Sample 4K Displacement maps once to drive both Height-Lerp & distance-faded grazing-angle POM!
    d_grass = make_tex_param(mat, "GrassDisp", photo_tex["aerial_grass_rock"]["Displacement"], -1320, -960, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE, shared_wrap=True)
    d_dirt = make_tex_param(mat, "DirtDisp", photo_tex["dirt_aerial_02"]["Displacement"], -1320, -780, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE, shared_wrap=True)
    d_rock = make_tex_param(mat, "RockDisp", photo_tex["cliff_side"]["Displacement"], -1320, -600, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE, shared_wrap=True)
    d_road = make_tex_param(mat, "RoadDisp", photo_tex["gravel_road"]["Displacement"], -1320, -420, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE, shared_wrap=True)
    GRAPH.connect_material_expressions(uv_near, "", d_grass, "UVs")
    GRAPH.connect_material_expressions(uv_near, "", d_dirt, "UVs")
    GRAPH.connect_material_expressions(uv_cliff, "", d_rock, "UVs")
    GRAPH.connect_material_expressions(uv_road, "", d_road, "UVs")

    # Distance-faded subtle parallax offset (POM micro-relief within 0..95 m, catching low afternoon sun!)
    pom_uv_near = make_custom(
        mat, "POM Offset Near UV (0..95m)",
        ["UV", "CamVec", "PixDepth", "HG", "HD", "HRd"],
        """
        float fade = 1.0 - smoothstep(2500.0, 9500.0, PixDepth);
        float h = (HG + HD + HRd) * 0.333 - 0.5;
        float2 off = CamVec.xy / max(abs(CamVec.z), 0.35) * (h * 0.032 * fade);
        return UV + off;
        """,
        unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1080, -620,
    )
    GRAPH.connect_material_expressions(uv_near, "", pom_uv_near, "UV")
    GRAPH.connect_material_expressions(cam_vec, "", pom_uv_near, "CamVec")
    GRAPH.connect_material_expressions(pixel_depth, "", pom_uv_near, "PixDepth")
    GRAPH.connect_material_expressions(d_grass, "", pom_uv_near, "HG")
    GRAPH.connect_material_expressions(d_dirt, "", pom_uv_near, "HD")
    GRAPH.connect_material_expressions(d_road, "", pom_uv_near, "HRd")

    # Load all 6 real 4K photogrammetry PBR layer stacks (Diffuse + nor_dx + ARM) using shared wrap samplers!
    def layer_nodes(prefix: str, aid: str, y_base: int, uv_expr):
        tc = make_tex_param(mat, f"{prefix}Color", photo_tex[aid]["Diffuse"], -860, y_base, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, shared_wrap=True)
        tn = make_tex_param(mat, f"{prefix}Normal", photo_tex[aid]["nor_dx"], -860, y_base + 140, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, shared_wrap=True)
        ta = make_tex_param(mat, f"{prefix}ARM", photo_tex[aid]["arm"], -860, y_base + 280, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, shared_wrap=True)
        GRAPH.connect_material_expressions(uv_expr, "", tc, "UVs")
        GRAPH.connect_material_expressions(uv_expr, "", tn, "UVs")
        GRAPH.connect_material_expressions(uv_expr, "", ta, "UVs")
        return tc, tn, ta

    g_c, g_n, g_arm = layer_nodes("Grass", "aerial_grass_rock", -1200, pom_uv_near)
    d_c, d_n, d_arm = layer_nodes("Dirt", "dirt_aerial_02", -760, pom_uv_near)
    r_c, r_n, r_arm = layer_nodes("Rock", "cliff_side", -320, uv_cliff)
    rd_c, rd_n, rd_arm = layer_nodes("Road", "gravel_road", 120, uv_road)
    m_c, m_n, m_arm = layer_nodes("Mud", "brown_mud_rocks_01", 560, pom_uv_near)
    s_c, s_n, s_arm = layer_nodes("Sand", "coast_sand_rocks_02", 1000, uv_near)

    # Secondary macro-scale rotated anti-tiling diffuse samples (42m, 37deg)
    g_mid = make_tex_param(mat, "GrassColorMid", photo_tex["aerial_grass_rock"]["Diffuse"], -860, -1380, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, shared_wrap=True)
    d_mid = make_tex_param(mat, "DirtColorMid", photo_tex["dirt_aerial_02"]["Diffuse"], -860, -1520, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, shared_wrap=True)
    r_mid = make_tex_param(mat, "RockColorMid", photo_tex["cliff_side"]["Diffuse"], -860, -1660, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, shared_wrap=True)
    GRAPH.connect_material_expressions(uv_mid, "", g_mid, "UVs")
    GRAPH.connect_material_expressions(uv_mid, "", d_mid, "UVs")
    GRAPH.connect_material_expressions(uv_mid, "", r_mid, "UVs")

    # Biome parameters driven live from MPC_BiomeTerrain (zero-stall Nanite + RVT hot-swap!)
    p_slope_min = make_scalar(mat, "RockSlopeMin", 0.78, -520, -900)
    p_slope_max = make_scalar(mat, "RockSlopeMax", 0.91, -520, -820)
    p_macro_str = make_scalar(mat, "MacroVariation", 0.28, -520, -740)

    def make_mpc_param(param_name: str, y: int):
        node = GRAPH.create_material_expression(mat, unreal.MaterialExpressionCollectionParameter, -520, y)
        node.set_editor_property("collection", mpc)
        node.set_editor_property("parameter_name", param_name)
        return node

    p_grass_tint = make_mpc_param("GrassTint", -640)
    p_dirt_tint = make_mpc_param("DirtTint", -540)
    p_sand_tint = make_mpc_param("SandTint", -440)
    p_rock_tint = make_mpc_param("RockTint", -340)
    p_road_tint = make_mpc_param("RoadTint", -240)
    p_grass_bias = make_mpc_param("BiomeGrassStrength", -140)

    burn_nodes = []
    for idx in range(8):
        cp = make_mpc_param(f"CraterBurn{idx}", 1380 + idx * 70)
        burn_nodes.append(cp)

    scorch_node = make_custom(
        mat, "Crater Burn & Grass Suppression Ring Buffer",
        ["WorldPos"] + [f"B{i}" for i in range(8)],
        """
        float burn = 0.0;
        float4 arr[8] = {B0, B1, B2, B3, B4, B5, B6, B7};
        for (int i = 0; i < 8; ++i)
        {
            if (arr[i].z > 1.0 && arr[i].w > 0.01)
            {
                float d = length(WorldPos.xy - arr[i].xy);
                float m = 1.0 - smoothstep(arr[i].z * 0.40, arr[i].z * 1.40, d);
                burn = max(burn, m * arr[i].w);
            }
        }
        return saturate(burn);
        """,
        unreal.CustomMaterialOutputType.CMOT_FLOAT1, -180, 1460,
    )
    GRAPH.connect_material_expressions(world_pos, "", scorch_node, "WorldPos")
    for idx, cp in enumerate(burn_nodes):
        GRAPH.connect_material_expressions(cp, "", scorch_node, f"B{idx}")

    # Combined PBR Albedo + Roughness + AO solver (Height-Lerp + dry straw patches + RoadDetail ruts/crown/verge!)
    pbr_col_pack = make_custom(
        mat, "4K PBR Auto-Material (Dry Straw + Road Ruts/Crown + Grain + Anti-Tiling)",
        [
            "WorldPos", "VNorm", "PixDepth", "Splat", "SplatA", "RoadDet",
            "GrassC", "GrassMid", "DirtC", "DirtMid", "RockC", "RockMid", "RoadC", "MudC", "SandC",
            "GrassH", "DirtH", "RockH", "RoadH",
            "GrassARM", "DirtARM", "RockARM", "RoadARM", "MudARM", "SandARM",
            "SlopeMin", "SlopeMax", "MacroStr", "GrassBias",
            "GrassTint", "DirtTint", "SandTint", "RockTint", "RoadTint", "Scorch",
        ],
        """
        // Macro multi-octave breakup eliminates angled RTS tiling completely
        float2 p1 = WorldPos.xy / 9400.0;
        float2 fp1 = frac(p1); fp1 = fp1 * fp1 * (3.0 - 2.0 * fp1);
        float a00 = frac(sin(dot(floor(p1), float2(12.9898, 78.233))) * 43758.5453);
        float a10 = frac(sin(dot(floor(p1) + float2(1,0), float2(12.9898, 78.233))) * 43758.5453);
        float a01 = frac(sin(dot(floor(p1) + float2(0,1), float2(12.9898, 78.233))) * 43758.5453);
        float a11 = frac(sin(dot(floor(p1) + float2(1,1), float2(12.9898, 78.233))) * 43758.5453);
        float macroN = lerp(lerp(a00, a10, fp1.x), lerp(a01, a11, fp1.x), fp1.y);
        float2 p2 = WorldPos.xy / 2800.0;
        float2 fp2 = frac(p2); fp2 = fp2 * fp2 * (3.0 - 2.0 * fp2);
        float b00 = frac(sin(dot(floor(p2), float2(41.123, 19.731))) * 29311.371);
        float b10 = frac(sin(dot(floor(p2) + float2(1,0), float2(41.123, 19.731))) * 29311.371);
        float b01 = frac(sin(dot(floor(p2) + float2(0,1), float2(41.123, 19.731))) * 29311.371);
        float b11 = frac(sin(dot(floor(p2) + float2(1,1), float2(41.123, 19.731))) * 29311.371);
        float mesoN = lerp(lerp(b00, b10, fp2.x), lerp(b01, b11, fp2.x), fp2.y);
        // Second detail noise layer (16 m + 4.8 m) breaks up green meadows with dry yellow-brown soil/straw patches!
        float2 p3 = WorldPos.xy / 1600.0;
        float2 fp3 = frac(p3); fp3 = fp3 * fp3 * (3.0 - 2.0 * fp3);
        float c00 = frac(sin(dot(floor(p3), float2(73.156, 31.419))) * 51823.713);
        float c10 = frac(sin(dot(floor(p3) + float2(1,0), float2(73.156, 31.419))) * 51823.713);
        float c01 = frac(sin(dot(floor(p3) + float2(0,1), float2(73.156, 31.419))) * 51823.713);
        float c11 = frac(sin(dot(floor(p3) + float2(1,1), float2(73.156, 31.419))) * 51823.713);
        float dryMacro = lerp(lerp(c00, c10, fp3.x), lerp(c01, c11, fp3.x), fp3.y);
        float2 p4 = WorldPos.xy / 480.0;
        float2 fp4 = frac(p4); fp4 = fp4 * fp4 * (3.0 - 2.0 * fp4);
        float d00 = frac(sin(dot(floor(p4), float2(19.317, 91.713))) * 37199.137);
        float d10 = frac(sin(dot(floor(p4) + float2(1,0), float2(19.317, 91.713))) * 37199.137);
        float d01 = frac(sin(dot(floor(p4) + float2(0,1), float2(19.317, 91.713))) * 37199.137);
        float d11 = frac(sin(dot(floor(p4) + float2(1,1), float2(19.317, 91.713))) * 37199.137);
        float dryFine = lerp(lerp(d00, d10, fp4.x), lerp(d01, d11, fp4.x), fp4.y);
        float dryPatchN = smoothstep(0.46, 0.78, dryMacro * 0.65 + dryFine * 0.35);

        float macroMod = 1.0 + ((macroN * 0.65 + mesoN * 0.35) - 0.5) * 2.0 * MacroStr;

        // Height-Lerp helper: lets gravel stones/rocks poke organically through grass & dirt!
        float upDot = saturate(VNorm.z + (macroN - 0.5) * 0.12);
        float cliffRaw = saturate(max(smoothstep(SlopeMax, SlopeMin, upDot), Splat.g * 0.88));
        float moistRaw = saturate(Splat.b * GrassBias * (0.72 + 0.52 * mesoN));
        float roadRaw = saturate(SplatA);
        float mudRaw = saturate(Splat.r);

        // Distance- + noise-driven near->42m macro blend annihilates hillside grid stripes!
        float distMacro = smoothstep(3500.0, 14500.0, PixDepth);
        float midBlend = saturate(max(0.32 + 0.42 * macroN, distMacro * 0.78));
        float3 hueShift = lerp(float3(0.90, 1.05, 0.88), float3(1.08, 0.96, 0.86), mesoN);
        float3 baseGrass = lerp(GrassC, GrassMid, midBlend) * GrassTint * hueShift * macroMod;
        float3 dryStrawCol = lerp(DirtC, GrassC, 0.30) * float3(0.74, 0.64, 0.36) * macroMod;
        float3 grassCol = lerp(baseGrass, dryStrawCol, dryPatchN * 0.58 * saturate(GrassBias));
        // Stronger 42m rotated macro blend softens diagonal veins under AfghanArid ochre banks
        float dirtMidBlend = saturate(max(0.56 + 0.32 * macroN, distMacro * 0.85));
        float3 dirtCol = lerp(DirtC, DirtMid, dirtMidBlend) * DirtTint * macroMod;
        float3 sandCol = SandC * SandTint * macroMod;
        float3 rockCol = lerp(RockC, RockMid, midBlend) * RockTint * (0.84 + 0.32 * mesoN) * macroMod;
        float3 mudCol = MudC * float3(0.72, 0.70, 0.66) * macroMod;
        float3 roadCol = RoadC * RoadTint * (0.78 + 0.44 * mesoN) * (0.72 + 0.62 * RoadH);

        // Widened roughness micro-variation catches grazing afternoon sunlight at squad camera height
        float gRough = clamp(0.55 + (GrassARM.g - 0.5) * 1.40 + dryPatchN * 0.12, 0.50, 0.98);
        float dRough = clamp(0.55 + (DirtARM.g - 0.5) * 1.40, 0.50, 0.98);
        float rRough = clamp(RockARM.g, 0.78, 0.96);
        float sRough = clamp(SandARM.g, 0.78, 0.96);
        float mRough = clamp(0.55 + (MudARM.g - 0.5) * 1.40, 0.50, 0.98);

        // Height-contrast weights + rough noise-dithered road shoulder breakup (RoadDetail.b)
        float wGrass = smoothstep(0.18, 0.62, moistRaw + (GrassH - DirtH) * 0.28);
        float wRock = smoothstep(0.22, 0.68, cliffRaw + (RockH - 0.45) * 0.30 * (cliffRaw > 0.05 ? 1.0 : 0.0));
        float vergeFray = (RoadDet.b - 0.35) * 0.52 + (dryFine - 0.5) * 0.34;
        float wRoad = smoothstep(0.18, 0.68, roadRaw + vergeFray + (RoadH - GrassH) * 0.40 * (roadRaw > 0.04 ? 1.0 : 0.0));

        // Height-based sandy pebble low-elevation band near river
        float sandBand = saturate(1.0 - smoothstep(-100.0, 380.0, WorldPos.z));
        float3 col = lerp(dirtCol, sandCol, sandBand * 0.62);
        float rough = lerp(dRough, sRough, sandBand * 0.62);
        float ao = lerp(DirtARM.r, SandARM.r, sandBand * 0.62);

        col = lerp(col, grassCol, wGrass);
        rough = lerp(rough, gRough, wGrass);
        ao = lerp(ao, GrassARM.r, wGrass);

        // Riverbank mud & cobbles
        col = lerp(col, mudCol, mudRaw * 0.88);
        rough = lerp(rough, mRough, mudRaw * 0.88);
        ao = lerp(ao, MudARM.r, mudRaw * 0.88);

        // Stratified cliff rock & scree
        col = lerp(col, rockCol, wRock);
        rough = lerp(rough, rRough, wRock);
        ao = lerp(ao, RockARM.r, wRock);

        // Continuous uneven compacted-dirt road driven by 3-scale world-space noise (ZERO repeating tire-rut striping!)
        struct FRoadN
        {
            float Hash(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
            float Noise(float2 p)
            {
                float2 i = floor(p), f = frac(p);
                f = f * f * (3.0 - 2.0 * f);
                return lerp(lerp(Hash(i), Hash(i + float2(1,0)), f.x),
                            lerp(Hash(i + float2(0,1)), Hash(i + float2(1,1)), f.x), f.y);
            }
        };
        FRoadN RN;
        float roadMacro = RN.Noise(WorldPos.xy / 1800.0 + float2(9.1, -4.3));
        float roadMeso  = RN.Noise(WorldPos.xy / 550.0 - float2(2.7, 6.4));
        float roadFine  = RN.Noise(WorldPos.xy / 210.0 + float2(-5.2, 3.8));
        float roadVar   = roadMacro * 0.45 + roadMeso * 0.35 + roadFine * 0.20;
        float3 roadBlendTex = lerp(RoadC, DirtMid, 0.26 + 0.22 * roadMacro);
        float3 compRoad = roadBlendTex * RoadTint * (0.82 + 0.34 * roadVar) * (0.78 + 0.44 * RoadH);
        compRoad = lerp(compRoad, compRoad * 1.08 + float3(0.02, 0.016, 0.01), saturate(RoadDet.g) * 0.35 * roadFine);
        float rdRough = clamp(0.76 + (RoadARM.g - 0.5) * 0.45 + (roadVar - 0.5) * 0.18, 0.72, 0.95);
        col = lerp(col, compRoad, wRoad);
        rough = lerp(rough, rdRough, wRoad);
        ao = lerp(ao, RoadARM.r * (0.86 + 0.14 * roadFine), wRoad);

        // Wet shoreline band (WorldPos.z < +38cm): darker glossy wet mud/pebbles ONLY near water!
        float wetBand = saturate(1.0 - smoothstep(-25.0, 38.0, WorldPos.z));
        col *= lerp(1.0, 0.44, wetBand * 0.92);
        rough = lerp(rough, 0.18, wetBand * 0.86);

        // Crater scorch darkening
        col = lerp(col, float3(0.045, 0.038, 0.032), Scorch * 0.90);
        rough = lerp(rough, 0.96, Scorch);
        ao *= lerp(1.0, 0.35, Scorch);

        // Return BaseColor + packed Roughness in .a (AO emitted by sibling custom node)
        return float4(col, saturate(rough));
        """,
        unreal.CustomMaterialOutputType.CMOT_FLOAT4, -60, -240,
    )
    for src, spin, dpin in (
        (world_pos, "", "WorldPos"), (vertex_norm, "", "VNorm"), (pixel_depth, "", "PixDepth"),
        (t_splat, "", "Splat"), (t_splat, "A", "SplatA"), (t_road_det, "", "RoadDet"),
        (g_c, "", "GrassC"), (g_mid, "", "GrassMid"), (d_c, "", "DirtC"), (d_mid, "", "DirtMid"),
        (r_c, "", "RockC"), (r_mid, "", "RockMid"), (rd_c, "", "RoadC"), (m_c, "", "MudC"), (s_c, "", "SandC"),
        (d_grass, "", "GrassH"), (d_dirt, "", "DirtH"), (d_rock, "", "RockH"), (d_road, "", "RoadH"),
        (g_arm, "", "GrassARM"), (d_arm, "", "DirtARM"), (r_arm, "", "RockARM"), (rd_arm, "", "RoadARM"),
        (m_arm, "", "MudARM"), (s_arm, "", "SandARM"),
        (p_slope_min, "", "SlopeMin"), (p_slope_max, "", "SlopeMax"), (p_macro_str, "", "MacroStr"),
        (p_grass_bias, "", "GrassBias"),
        (p_grass_tint, "", "GrassTint"), (p_dirt_tint, "", "DirtTint"), (p_sand_tint, "", "SandTint"),
        (p_rock_tint, "", "RockTint"), (p_road_tint, "", "RoadTint"), (scorch_node, "", "Scorch"),
    ):
        GRAPH.connect_material_expressions(src, spin, pbr_col_pack, dpin)

    rgb_mask = make_mask(mat, True, True, True, False, 260, -300)
    rough_mask = make_mask(mat, False, False, False, True, 260, -160)
    GRAPH.connect_material_expressions(pbr_col_pack, "", rgb_mask, "")
    GRAPH.connect_material_expressions(pbr_col_pack, "", rough_mask, "")

    ao_node = make_custom(
        mat, "Scanned PBR Ambient Occlusion",
        ["VNorm", "Splat", "SplatA", "GrassARM", "DirtARM", "RockARM", "RoadARM", "MudARM", "SlopeMin", "SlopeMax", "GrassBias", "Scorch"],
        """
        float cliff = saturate(max(smoothstep(SlopeMax, SlopeMin, saturate(VNorm.z)), Splat.g * 0.85));
        float moist = saturate(Splat.b * GrassBias);
        float ao = lerp(DirtARM.r, GrassARM.r, moist);
        ao = lerp(ao, MudARM.r, saturate(Splat.r) * 0.85);
        ao = lerp(ao, RockARM.r, cliff);
        ao = lerp(ao, RoadARM.r, saturate(SplatA));
        return saturate(lerp(ao, 0.25, Scorch));
        """,
        unreal.CustomMaterialOutputType.CMOT_FLOAT1, 260, -20,
    )
    for src, spin, dpin in (
        (vertex_norm, "", "VNorm"), (t_splat, "", "Splat"), (t_splat, "A", "SplatA"),
        (g_arm, "", "GrassARM"), (d_arm, "", "DirtARM"), (r_arm, "", "RockARM"), (rd_arm, "", "RoadARM"), (m_arm, "", "MudARM"),
        (p_slope_min, "", "SlopeMin"), (p_slope_max, "", "SlopeMax"), (p_grass_bias, "", "GrassBias"), (scorch_node, "", "Scorch"),
    ):
        GRAPH.connect_material_expressions(src, spin, ao_node, dpin)

    # View-independent blended normal for RVT Output
    rvt_norm = make_custom(
        mat, "RVT Blended Scanned Normal",
        ["VNorm", "Splat", "SplatA", "GrassN", "DirtN", "RockN", "RoadN", "MudN", "SlopeMin", "SlopeMax", "GrassBias"],
        """
        float cliff = saturate(max(smoothstep(SlopeMax, SlopeMin, saturate(VNorm.z)), Splat.g * 0.85));
        float moist = saturate(Splat.b * GrassBias);
        float3 n = lerp(DirtN, GrassN, moist);
        n = lerp(n, MudN, saturate(Splat.r) * 0.85);
        n = lerp(n, RockN, cliff);
        n = lerp(n, RoadN, saturate(SplatA));
        return normalize(n);
        """,
        unreal.CustomMaterialOutputType.CMOT_FLOAT3, -60, 260,
    )
    # High-contrast distance-faded normal + 1.4 m micro-detail grain for squad camera height!
    direct_norm = make_custom(
        mat, "Direct Blended Normal + Micro Grain + Grazing Relief Boost",
        ["VNorm", "PixDepth", "Splat", "SplatA", "RoadDet", "GrassN", "DirtN", "RockN", "RoadN", "MudN", "MicroN", "SlopeMin", "SlopeMax", "GrassBias"],
        """
        float cliff = saturate(max(smoothstep(SlopeMax, SlopeMin, saturate(VNorm.z)), Splat.g * 0.85));
        float moist = saturate(Splat.b * GrassBias);
        float3 n = lerp(DirtN, GrassN, moist);
        n = lerp(n, MudN, saturate(Splat.r) * 0.85);
        n = lerp(n, RockN, cliff);
        n = lerp(n, RoadN, saturate(SplatA));
        // Close-range 1.4 m micro-detail grain blended smoothly over 14..38 m
        float microFade = 1.0 - smoothstep(1400.0, 3800.0, PixDepth);
        n.xy += MicroN.xy * (0.48 * microFade);
        // Smooth distance-faded normal relief (no tire-rut striping)
        float distFade = saturate((PixDepth - 5500.0) / 14000.0);
        n.xy *= lerp(2.45, 0.65, distFade);
        return normalize(n);
        """,
        unreal.CustomMaterialOutputType.CMOT_FLOAT3, -60, 440,
    )
    for src, spin, dpin in (
        (vertex_norm, "", "VNorm"), (t_splat, "", "Splat"), (t_splat, "A", "SplatA"),
        (g_n, "", "GrassN"), (d_n, "", "DirtN"), (r_n, "", "RockN"), (rd_n, "", "RoadN"), (m_n, "", "MudN"),
        (p_slope_min, "", "SlopeMin"), (p_slope_max, "", "SlopeMax"), (p_grass_bias, "", "GrassBias"),
    ):
        GRAPH.connect_material_expressions(src, spin, rvt_norm, dpin)
        GRAPH.connect_material_expressions(src, spin, direct_norm, dpin)
    GRAPH.connect_material_expressions(pixel_depth, "", direct_norm, "PixDepth")
    GRAPH.connect_material_expressions(t_road_det, "", direct_norm, "RoadDet")
    GRAPH.connect_material_expressions(t_micro_n, "", direct_norm, "MicroN")

    # Standard PBR outputs
    GRAPH.connect_material_property(rgb_mask, "", unreal.MaterialProperty.MP_BASE_COLOR)
    GRAPH.connect_material_property(rough_mask, "", unreal.MaterialProperty.MP_ROUGHNESS)
    GRAPH.connect_material_property(ao_node, "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    GRAPH.connect_material_property(direct_norm, "", unreal.MaterialProperty.MP_NORMAL)

    # Runtime Virtual Texture Output
    rvt_out = GRAPH.create_material_expression(mat, unreal.MaterialExpressionRuntimeVirtualTextureOutput, 540, 120)
    ws_z = make_mask(mat, False, False, True, False, 260, 180)
    GRAPH.connect_material_expressions(world_pos, "", ws_z, "")
    GRAPH.connect_material_expressions(rgb_mask, "", rvt_out, "BaseColor")
    GRAPH.connect_material_expressions(rough_mask, "", rvt_out, "Roughness")
    GRAPH.connect_material_expressions(rvt_norm, "", rvt_out, "Normal")
    GRAPH.connect_material_expressions(ws_z, "", rvt_out, "WorldHeight")

    # Landscape Grass Output (dense valley-floor carpet creeping into frayed outer road verges!)
    grass_mask = make_custom(
        mat, "Grass Mask (Moisture - RoadCore - Cliff - Mud - Scorch)",
        ["Splat", "SplatA", "VNorm", "SlopeMin", "SlopeMax", "GrassBias", "Scorch"],
        """
        float rockMask = saturate(max(smoothstep(SlopeMax, SlopeMin, saturate(VNorm.z)), Splat.g));
        float baseValley = pow(saturate(Splat.b * 1.45), 0.72) * saturate(max(GrassBias, 0.35));
        float roadClear = 1.0 - smoothstep(0.32, 0.78, SplatA);
        float keep = baseValley * roadClear * (1.0 - rockMask) * (1.0 - saturate(Splat.r * 1.2)) * (1.0 - Scorch);
        return saturate(keep);
        """,
        unreal.CustomMaterialOutputType.CMOT_FLOAT1, 200, 560,
    )
    for src, spin, dpin in (
        (t_splat, "", "Splat"), (t_splat, "A", "SplatA"), (vertex_norm, "", "VNorm"),
        (p_slope_min, "", "SlopeMin"), (p_slope_max, "", "SlopeMax"), (p_grass_bias, "", "GrassBias"), (scorch_node, "", "Scorch"),
    ):
        GRAPH.connect_material_expressions(src, spin, grass_mask, dpin)

    grass_out = GRAPH.create_material_expression(mat, unreal.MaterialExpressionLandscapeGrassOutput, 540, 560)
    g_input = unreal.GrassInput()
    g_input.set_editor_property("name", "ValleyGrass")
    g_input.set_editor_property("grass_type", lgt)
    grass_out.set_editor_property("grass_types", [g_input])
    grass_conn_ok = GRAPH.connect_material_expressions(grass_mask, "", grass_out, "ValleyGrass")
    if not grass_conn_ok:
        grass_conn_ok = GRAPH.connect_material_expressions(grass_mask, "", grass_out, "Input0")
    unreal.log(f"TERRAIN_GRASS_OUT_CONN ok={bool(grass_conn_ok)}")

    # Landscape Physical Material Output
    pm_node = GRAPH.create_material_expression(mat, unreal.MaterialExpressionLandscapePhysicalMaterialOutput, 540, 760)
    pm_inputs = []
    for key in ("PM_Grass", "PM_Dirt", "PM_Sand", "PM_Rock", "PM_Mud", "PM_GravelRoad"):
        pi = unreal.PhysicalMaterialInput()
        pi.set_editor_property("physical_material", phys_mats[key])
        pm_inputs.append(pi)
    pm_node.set_editor_property("inputs", pm_inputs)

    w_rock = make_custom(mat, "PM Rock Weight", ["VNorm", "Splat", "SlopeMin", "SlopeMax"],
        "return saturate(max(smoothstep(SlopeMax, SlopeMin, saturate(VNorm.z)), Splat.g * 0.85));",
        unreal.CustomMaterialOutputType.CMOT_FLOAT1, 200, 740)
    GRAPH.connect_material_expressions(vertex_norm, "", w_rock, "VNorm")
    GRAPH.connect_material_expressions(t_splat, "", w_rock, "Splat")
    GRAPH.connect_material_expressions(p_slope_min, "", w_rock, "SlopeMin")
    GRAPH.connect_material_expressions(p_slope_max, "", w_rock, "SlopeMax")

    w_road = make_custom(mat, "PM Road Weight", ["SplatA"], "return saturate(SplatA);", unreal.CustomMaterialOutputType.CMOT_FLOAT1, 200, 840)
    w_mud = make_custom(mat, "PM Mud Weight", ["Splat"], "return saturate(Splat.r);", unreal.CustomMaterialOutputType.CMOT_FLOAT1, 200, 920)
    w_sand = make_custom(mat, "PM Sand Weight", ["WorldPos"], "return saturate(1.0 - smoothstep(-100.0, 380.0, WorldPos.z)) * 0.85;", unreal.CustomMaterialOutputType.CMOT_FLOAT1, 200, 1000)
    w_dirt = make_custom(mat, "PM Dirt Weight", ["Splat", "GrassBias"], "return saturate(1.0 - Splat.b * GrassBias);", unreal.CustomMaterialOutputType.CMOT_FLOAT1, 200, 1080)
    GRAPH.connect_material_expressions(t_splat, "A", w_road, "SplatA")
    GRAPH.connect_material_expressions(t_splat, "", w_mud, "Splat")
    GRAPH.connect_material_expressions(world_pos, "", w_sand, "WorldPos")
    GRAPH.connect_material_expressions(t_splat, "", w_dirt, "Splat")
    GRAPH.connect_material_expressions(p_grass_bias, "", w_dirt, "GrassBias")

    for idx, src in enumerate((grass_mask, w_dirt, w_sand, w_rock, w_mud, w_road)):
        for pin_name in (f"Input{idx}", str(idx), pm_inputs[idx].get_editor_property("physical_material").get_name()):
            if GRAPH.connect_material_expressions(src, "", pm_node, pin_name):
                break

    GRAPH.recompile_material(mat)
    EDITOR.save_loaded_asset(mat, False)
    unreal.log("TERRAIN_MATERIAL_OK M_Riverfront_Landscape_Master (4K PBR)")
    return mat


def create_biome_instances(master: unreal.Material) -> None:
    mi_temp = get_or_create_asset("MI_Terrain_TemperateValley", DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    GRAPH.set_material_instance_parent(mi_temp, master)
    GRAPH.update_material_instance(mi_temp)
    EDITOR.save_loaded_asset(mi_temp, False)

    mi_arid = get_or_create_asset("MI_Terrain_AfghanArid", DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    GRAPH.set_material_instance_parent(mi_arid, master)
    GRAPH.update_material_instance(mi_arid)
    EDITOR.save_loaded_asset(mi_arid, False)
    unreal.log("TERRAIN_BIOME_INSTANCES_OK TemperateValley + AfghanArid")


def build_single_layer_water(rvt_h: unreal.RuntimeVirtualTexture) -> unreal.Material:
    _ = rvt_h
    path = f"{DEST}/M_Riverfront_SLW"
    if EDITOR.does_asset_exist(path):
        EDITOR.delete_asset(path)
    mat = TOOLS.create_asset("M_Riverfront_SLW", DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_SINGLE_LAYER_WATER)
    mat.set_editor_property("two_sided", True)

    time_n = GRAPH.create_material_expression(mat, unreal.MaterialExpressionTime, -1200, 140)
    wp = GRAPH.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1200, -40)

    # Pixel-exact world-aligned water depth texture (ZERO RVT coarse-tile rectangular foam blocks!)
    depth_uv = make_custom(
        mat, "WaterDepth UV (-504..+504 m -> 0..1)",
        ["WorldPos"],
        "return saturate((WorldPos.xy + 50400.0) / 100800.0);",
        unreal.CustomMaterialOutputType.CMOT_FLOAT2, -960, 440,
    )
    t_depth = make_tex_param(mat, "WaterDepthMap", f"{DEST}/T_Valley_WaterDepth", -680, 440, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE, shared_wrap=False)
    GRAPH.connect_material_expressions(wp, "", depth_uv, "WorldPos")
    GRAPH.connect_material_expressions(depth_uv, "", t_depth, "UVs")

    uv_n1 = make_custom(mat, "Water Normal UV1", ["WorldPos", "Time"],
        "return WorldPos.xy / 620.0 + float2(Time * 0.055, Time * 0.014);",
        unreal.CustomMaterialOutputType.CMOT_FLOAT2, -960, -240)
    uv_n2 = make_custom(mat, "Water Normal UV2 (rot37)", ["WorldPos", "Time"],
        "float2 p = WorldPos.xy / 290.0; float c = 0.7986; float s = 0.6018; return float2(c*p.x - s*p.y, s*p.x + c*p.y) + float2(Time * 0.095, -Time * 0.022);",
        unreal.CustomMaterialOutputType.CMOT_FLOAT2, -960, -80)
    uv_f1 = make_custom(mat, "Water Foam UV1", ["WorldPos", "Time"],
        "return WorldPos.xy / 440.0 + float2(Time * 0.032, 0.0);",
        unreal.CustomMaterialOutputType.CMOT_FLOAT2, -960, 120)
    uv_f2 = make_custom(mat, "Water Foam UV2 (rot37)", ["WorldPos", "Time"],
        "float2 p = WorldPos.xy / 210.0; float c = 0.7986; float s = 0.6018; return float2(c*p.x - s*p.y, s*p.x + c*p.y) + float2(Time * 0.055, -Time * 0.014);",
        unreal.CustomMaterialOutputType.CMOT_FLOAT2, -960, 280)
    for node in (uv_n1, uv_n2, uv_f1, uv_f2):
        GRAPH.connect_material_expressions(wp, "", node, "WorldPos")
        GRAPH.connect_material_expressions(time_n, "", node, "Time")

    t_norm1 = make_tex_param(mat, "WaterNormal1", f"{DEST}/T_Water_Normal", -680, -260, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    t_norm2 = make_tex_param(mat, "WaterNormal2", f"{DEST}/T_Water_Normal", -680, -80, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    t_foam1 = make_tex_param(mat, "WaterFoam1", f"{DEST}/T_Water_Foam", -680, 120, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    t_foam2 = make_tex_param(mat, "WaterFoam2", f"{DEST}/T_Water_Foam", -680, 280, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    GRAPH.connect_material_expressions(uv_n1, "", t_norm1, "UVs")
    GRAPH.connect_material_expressions(uv_n2, "", t_norm2, "UVs")
    GRAPH.connect_material_expressions(uv_f1, "", t_foam1, "UVs")
    GRAPH.connect_material_expressions(uv_f2, "", t_foam2, "UVs")

    # Shallow translucent edge fading into darker murky river water + organic lacy shoreline foam!
    depth_foam = make_custom(
        mat, "Translucent Depth + Organic Shoreline Foam",
        ["DepthTex", "Foam1", "Foam2"],
        """
        float waterDepthCm = DepthTex * 250.0;
        float shore = 1.0 - smoothstep(2.0, 44.0, waterDepthCm + (Foam1.r - 0.5) * 28.0);
        float lacy = smoothstep(0.30, 0.80, Foam1.r * 0.62 + Foam2.r * 0.52);
        float foam = saturate(shore * lacy * 0.58);
        return float2(saturate(waterDepthCm / 150.0), foam);
        """,
        unreal.CustomMaterialOutputType.CMOT_FLOAT2, -380, 220,
    )
    GRAPH.connect_material_expressions(t_depth, "", depth_foam, "DepthTex")
    GRAPH.connect_material_expressions(t_foam1, "", depth_foam, "Foam1")
    GRAPH.connect_material_expressions(t_foam2, "", depth_foam, "Foam2")

    base_col = make_custom(
        mat, "Natural River Albedo + Foam",
        ["DF"],
        """
        // Murky realistic river water (NOT bright solid cyan ribbon!)
        float3 shallowCol = float3(0.09, 0.14, 0.12);
        float3 deepCol = float3(0.025, 0.055, 0.065);
        float3 waterCol = lerp(shallowCol, deepCol, DF.x);
        return lerp(waterCol, float3(0.84, 0.86, 0.84), DF.y);
        """,
        unreal.CustomMaterialOutputType.CMOT_FLOAT3, -120, -100,
    )
    GRAPH.connect_material_expressions(depth_foam, "", base_col, "DF")

    rough = make_custom(mat, "Water Roughness", ["DF"], "return lerp(0.04, 0.58, DF.y);", unreal.CustomMaterialOutputType.CMOT_FLOAT1, -120, 40)
    GRAPH.connect_material_expressions(depth_foam, "", rough, "DF")

    flow_norm = make_custom(mat, "Blended Dual-Scrolled Wave Normal", ["N1", "N2"],
        "return normalize(float3((N1.xy + N2.xy) * 0.52, 1.0));",
        unreal.CustomMaterialOutputType.CMOT_FLOAT3, -120, 180)
    GRAPH.connect_material_expressions(t_norm1, "", flow_norm, "N1")
    GRAPH.connect_material_expressions(t_norm2, "", flow_norm, "N2")

    slw_out = GRAPH.create_material_expression(mat, unreal.MaterialExpressionSingleLayerWaterMaterialOutput, 220, 260)
    c_scat = GRAPH.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -120, 340)
    c_scat.set_editor_property("constant", unreal.LinearColor(0.03, 0.09, 0.10, 1.0))
    c_abs = GRAPH.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -120, 440)
    c_abs.set_editor_property("constant", unreal.LinearColor(1.95, 0.88, 0.48, 1.0))
    c_phase = GRAPH.create_material_expression(mat, unreal.MaterialExpressionConstant, -120, 540)
    c_phase.set_editor_property("r", 0.35)
    c_spec = GRAPH.create_material_expression(mat, unreal.MaterialExpressionConstant, -120, 620)
    c_spec.set_editor_property("r", 0.85)

    GRAPH.connect_material_property(base_col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    GRAPH.connect_material_property(c_spec, "", unreal.MaterialProperty.MP_SPECULAR)
    GRAPH.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    GRAPH.connect_material_property(flow_norm, "", unreal.MaterialProperty.MP_NORMAL)
    GRAPH.connect_material_expressions(c_scat, "", slw_out, "ScatteringCoefficients")
    GRAPH.connect_material_expressions(c_abs, "", slw_out, "AbsorptionCoefficients")
    GRAPH.connect_material_expressions(c_phase, "", slw_out, "PhaseG")

    GRAPH.recompile_material(mat)
    EDITOR.save_loaded_asset(mat, False)
    unreal.log("TERRAIN_SLW_OK M_Riverfront_SLW (pixel-exact WaterDepthMap, zero RVT blocks)")
    return mat


def build_rvt_rock_material(
    photo_tex: dict[str, dict[str, str]],
    rvt_mat: unreal.RuntimeVirtualTexture,
    rvt_h: unreal.RuntimeVirtualTexture,
    crater_mesh: unreal.StaticMesh,
) -> unreal.Material:
    path = f"{DEST}/M_TerrainRock_RVT"
    if EDITOR.does_asset_exist(path):
        EDITOR.delete_asset(path)
    mat = TOOLS.create_asset("M_TerrainRock_RVT", DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("used_with_nanite", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)

    wp = GRAPH.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -960, -80)
    uv = GRAPH.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1160, -340)
    p_uv_scale = make_scalar(mat, "UVScale", 1.5, -1160, -240)
    uv_scaled = make_custom(mat, "Scaled UV", ["UV", "Scale"], "return UV * Scale;", unreal.CustomMaterialOutputType.CMOT_FLOAT2, -980, -340)
    GRAPH.connect_material_expressions(uv, "", uv_scaled, "UV")
    GRAPH.connect_material_expressions(p_uv_scale, "", uv_scaled, "Scale")

    t_col = make_tex_param(mat, "Albedo", photo_tex["cliff_side"]["Diffuse"], -760, -300, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    t_nrm = make_tex_param(mat, "Normal", photo_tex["cliff_side"]["nor_dx"], -760, -460, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    t_arm = make_tex_param(mat, "ARM", photo_tex["cliff_side"]["arm"], -760, -140, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    GRAPH.connect_material_expressions(uv_scaled, "", t_col, "UVs")
    GRAPH.connect_material_expressions(uv_scaled, "", t_nrm, "UVs")
    GRAPH.connect_material_expressions(uv_scaled, "", t_arm, "UVs")

    p_blend_h = make_scalar(mat, "BlendHeightCm", 46.0, -760, 40)
    p_scorch = make_scalar(mat, "ScorchAmount", 0.0, -760, 120)

    s_rvt_m = GRAPH.create_material_expression(mat, unreal.MaterialExpressionRuntimeVirtualTextureSample, -760, 220)
    s_rvt_m.set_editor_property("virtual_texture", rvt_mat)
    s_rvt_m.set_editor_property("material_type", unreal.RuntimeVirtualTextureMaterialType.BASE_COLOR_NORMAL_ROUGHNESS)

    s_rvt_h = GRAPH.create_material_expression(mat, unreal.MaterialExpressionRuntimeVirtualTextureSample, -760, 420)
    s_rvt_h.set_editor_property("virtual_texture", rvt_h)
    s_rvt_h.set_editor_property("material_type", unreal.RuntimeVirtualTextureMaterialType.WORLD_HEIGHT)

    blend_col = make_custom(
        mat, "RVT Grounding Skirt Blend",
        ["RockC", "TerrainC", "WorldPos", "TerrainZ", "BlendH", "Scorch", "UV"],
        """
        float above = WorldPos.z - TerrainZ;
        if (Scorch > 0.01)
        {
            // Heavy crater mesh: deep charred blasted rubble inside bowl, churned topsoil on berm,
            // blending into surrounding RVT terrain ONLY along the outer feathered skirt (rNorm > 0.72)!
            float rNorm = length(UV - 0.5) * 2.0;
            float3 charredPit = lerp(float3(0.018, 0.015, 0.012), RockC * float3(0.18, 0.15, 0.12), saturate(rNorm * 1.1));
            float3 bermSoil = RockC * float3(0.38, 0.31, 0.25);
            float3 craterCol = lerp(charredPit, bermSoil, smoothstep(0.34, 0.72, rNorm));
            float skirtBlend = smoothstep(0.72, 0.98, rNorm) * (1.0 - smoothstep(0.0, max(BlendH, 4.0) * 0.65, above));
            return lerp(craterCol, TerrainC, saturate(skirtBlend));
        }
        float m = saturate(above / max(BlendH, 4.0));
        return lerp(TerrainC, RockC, smoothstep(0.0, 1.0, m));
        """,
        unreal.CustomMaterialOutputType.CMOT_FLOAT3, -240, -40,
    )
    GRAPH.connect_material_expressions(t_col, "", blend_col, "RockC")
    GRAPH.connect_material_expressions(s_rvt_m, "BaseColor", blend_col, "TerrainC")
    GRAPH.connect_material_expressions(wp, "", blend_col, "WorldPos")
    GRAPH.connect_material_expressions(s_rvt_h, "WorldHeight", blend_col, "TerrainZ")
    GRAPH.connect_material_expressions(p_blend_h, "", blend_col, "BlendH")
    GRAPH.connect_material_expressions(p_scorch, "", blend_col, "Scorch")
    GRAPH.connect_material_expressions(uv, "", blend_col, "UV")

    ao_mask = make_mask(mat, True, False, False, False, -240, 140)
    rough_mask = make_custom(mat, "Rock/Crater Matte Roughness", ["ARM"], "return max(ARM.g, 0.88);", unreal.CustomMaterialOutputType.CMOT_FLOAT1, -240, 220)
    GRAPH.connect_material_expressions(t_arm, "", ao_mask, "")
    GRAPH.connect_material_expressions(t_arm, "", rough_mask, "ARM")

    GRAPH.connect_material_property(blend_col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    GRAPH.connect_material_property(rough_mask, "", unreal.MaterialProperty.MP_ROUGHNESS)
    GRAPH.connect_material_property(ao_mask, "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    GRAPH.connect_material_property(t_nrm, "", unreal.MaterialProperty.MP_NORMAL)

    GRAPH.recompile_material(mat)
    EDITOR.save_loaded_asset(mat, False)

    # 4K scanned churned blasted-earth + seamless RVT skirt for Tier 2 Heavy Crater Rims!
    mi_crater = get_or_create_asset("MI_HeavyCrater_RVT", DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    GRAPH.set_material_instance_parent(mi_crater, mat)
    GRAPH.set_material_instance_texture_parameter_value(mi_crater, "Albedo", EDITOR.load_asset(photo_tex["dirt_aerial_02"]["Diffuse"]))
    GRAPH.set_material_instance_texture_parameter_value(mi_crater, "Normal", EDITOR.load_asset(photo_tex["dirt_aerial_02"]["nor_dx"]))
    GRAPH.set_material_instance_texture_parameter_value(mi_crater, "ARM", EDITOR.load_asset(photo_tex["dirt_aerial_02"]["arm"]))
    GRAPH.set_material_instance_scalar_parameter_value(mi_crater, "UVScale", 2.8)
    GRAPH.set_material_instance_scalar_parameter_value(mi_crater, "BlendHeightCm", 68.0)
    GRAPH.set_material_instance_scalar_parameter_value(mi_crater, "ScorchAmount", 0.78)
    GRAPH.update_material_instance(mi_crater)
    EDITOR.save_loaded_asset(mi_crater, False)

    crater_mesh.set_material(0, mi_crater)
    EDITOR.save_loaded_asset(crater_mesh, False)
    unreal.log("TERRAIN_RVT_ROCK_OK M_TerrainRock_RVT + MI_HeavyCrater_RVT (4K scanned PBR)")
    return mat


def build_pom_crater_material() -> unreal.Material:
    path = f"{DEST}/M_Crater_RVT_POM"
    if EDITOR.does_asset_exist(path):
        EDITOR.delete_asset(path)
    mat = TOOLS.create_asset("M_Crater_RVT_POM", DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)

    uv = GRAPH.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -820, 0)
    wp = GRAPH.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -820, 120)
    cam_vec = GRAPH.create_material_expression(mat, unreal.MaterialExpressionCameraVectorWS, -820, 240)

    # World-position-seeded irregular jagged blast crater with starburst ejecta scatter + analytical normal!
    pom = make_custom(
        mat, "Irregular Multi-Layer Blast Crater (RGB=Albedo, A=Opacity)",
        ["UV", "WorldPos", "CamVec"],
        """
        struct FBlast
        {
            float Hash(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
            float Noise(float2 p)
            {
                float2 i = floor(p), f = frac(p);
                f = f * f * (3.0 - 2.0 * f);
                return lerp(lerp(Hash(i), Hash(i + float2(1,0)), f.x),
                            lerp(Hash(i + float2(0,1)), Hash(i + float2(1,1)), f.x), f.y);
            }
            float Height(float2 p, float seed)
            {
                float r = length(p);
                float n1 = Noise(p * 3.2 + seed) * 0.55 + Noise(p * 7.5 - seed * 1.4) * 0.30 + Noise(p * 16.0 + seed * 2.3) * 0.15;
                float rw = r * (0.86 + n1 * 0.42);
                float bowl = smoothstep(0.08, 0.46, rw);
                float rim = exp(-pow((rw - 0.50) / 0.13, 2.0)) * (0.20 + 0.30 * n1);
                return saturate(bowl + rim - 0.14 * (1.0 - smoothstep(0.60, 0.96, r)));
            }
        };
        FBlast B;
        float seed = B.Hash(floor(WorldPos.xy / 120.0)) * 17.3;
        float2 p0 = UV * 2.0 - 1.0;
        // 10-step POM raymarch along view tangent for realistic sunken indentation
        float2 stepDir = -CamVec.xy * 0.024;
        float2 cur = p0;
        for (int i = 0; i < 10; ++i)
        {
            if (B.Height(cur, seed) >= 1.0 - (float(i) / 10.0)) break;
            cur += stepDir;
        }
        // 3-octave domain-warped FBM blast crater (ZERO radial spider spokes!)
        float n1 = B.Noise(cur * 3.2 + seed) * 0.55 + B.Noise(cur * 7.5 - seed * 1.4) * 0.30 + B.Noise(cur * 16.0 + seed * 2.3) * 0.15;
        float n2 = B.Noise(cur * 21.0 + seed * 3.7);
        float wX = (B.Noise(cur * 3.8 + float2(3.1, 0.7) + seed) - 0.5) * 0.24;
        float wY = (B.Noise(cur * 3.8 + float2(-1.4, 2.9) - seed) - 0.5) * 0.24;
        float r = length(cur + float2(wX, wY));
        float rw = r + (n1 - 0.5) * 0.28;

        float scorchCore = 1.0 - smoothstep(0.14, 0.50, rw);
        float dirtRim = exp(-pow((rw - 0.48) / 0.14, 2.0)) * (0.55 + 0.45 * n2);
        float ejecta = (1.0 - smoothstep(0.40, 0.96, rw)) * smoothstep(0.32, 0.80, n1);
        float specks = smoothstep(0.66, 0.86, n2) * (1.0 - smoothstep(0.35, 0.98, r));

        float3 charred = float3(0.018, 0.014, 0.011);
        float3 ashGrey = float3(0.058, 0.048, 0.040);
        float3 subsoil = float3(0.105, 0.075, 0.050);
        float3 col = lerp(ashGrey, subsoil, saturate(dirtRim * 0.80 + ejecta * 0.45));
        col = lerp(col, charred, saturate(scorchCore * 0.94 + specks * 0.52));
        float edgeFade = 1.0 - smoothstep(0.68, 0.98, length(p0) + (n1 - 0.5) * 0.16);
        float alpha = saturate(max(scorchCore * 0.96, max(ejecta * 0.72, max(dirtRim * 0.65, specks * 0.50)))) * edgeFade;
        return float4(col, alpha);
        """,
        unreal.CustomMaterialOutputType.CMOT_FLOAT4, -360, -40,
    )
    pom_nrm = make_custom(
        mat, "Crater Analytical Normal Relief",
        ["UV", "WorldPos"],
        """
        struct FCraterN
        {
            float Hash(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
            float Noise(float2 p)
            {
                float2 i = floor(p), f = frac(p);
                f = f * f * (3.0 - 2.0 * f);
                return lerp(lerp(Hash(i), Hash(i + float2(1,0)), f.x),
                            lerp(Hash(i + float2(0,1)), Hash(i + float2(1,1)), f.x), f.y);
            }
            float Fbm(float2 p, float seed)
            {
                return Noise(p * 3.2 + seed) * 0.55
                     + Noise(p * 7.5 - seed * 1.4) * 0.30
                     + Noise(p * 16.0 + seed * 2.3) * 0.15;
            }
            float H(float2 p, float seed)
            {
                float n = Fbm(p, seed);
                float rw = length(p) * (0.86 + n * 0.42);
                return smoothstep(0.08, 0.46, rw) + exp(-pow((rw - 0.50) / 0.13, 2.0)) * (0.20 + 0.30 * n);
            }
        };
        FCraterN C;
        float seed = C.Hash(floor(WorldPos.xy / 120.0)) * 17.3;
        float2 p = UV * 2.0 - 1.0;
        float e = 0.035;
        float nx = (C.H(p + float2(-e, 0), seed) - C.H(p + float2(e, 0), seed)) * 3.8;
        float ny = (C.H(p + float2(0, -e), seed) - C.H(p + float2(0, e), seed)) * 3.8;
        return normalize(float3(nx, ny, 1.0));
        """,
        unreal.CustomMaterialOutputType.CMOT_FLOAT3, -360, 220,
    )
    GRAPH.connect_material_expressions(uv, "", pom, "UV")
    GRAPH.connect_material_expressions(wp, "", pom, "WorldPos")
    GRAPH.connect_material_expressions(cam_vec, "", pom, "CamVec")
    GRAPH.connect_material_expressions(uv, "", pom_nrm, "UV")
    GRAPH.connect_material_expressions(wp, "", pom_nrm, "WorldPos")

    rgb = make_mask(mat, True, True, True, False, 40, -60)
    op = make_mask(mat, False, False, False, True, 40, 80)
    rough = GRAPH.create_material_expression(mat, unreal.MaterialExpressionConstant, 40, 180)
    rough.set_editor_property("r", 0.96)
    GRAPH.connect_material_expressions(pom, "", rgb, "")
    GRAPH.connect_material_expressions(pom, "", op, "")
    GRAPH.connect_material_property(rgb, "", unreal.MaterialProperty.MP_BASE_COLOR)
    GRAPH.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY)
    GRAPH.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    GRAPH.connect_material_property(pom_nrm, "", unreal.MaterialProperty.MP_NORMAL)

    GRAPH.recompile_material(mat)
    EDITOR.save_loaded_asset(mat, False)
    unreal.log("TERRAIN_POM_CRATER_OK M_Crater_RVT_POM (jagged starburst + normal relief)")
    return mat


def build_masked_grass_materials() -> None:
    """Import alpha-masked RGBA grass textures & build BLEND_MASKED + MSM_TWO_SIDED_FOLIAGE materials
    so grass_medium_01 & grass_bermuda_01 render as feathery sunlit blades instead of opaque black cards."""
    jobs = [
        (
            "T_GrassMedium_Masked_RGBA",
            SRC / "T_GrassMedium_Masked_RGBA.png",
            "M_ValleyGrass_Medium",
            "/Game/Riverfront/Terrain/Foliage/grass_medium_01/grass_medium_01_prepared",
        ),
        (
            "T_GrassBermuda_Masked_RGBA",
            SRC / "T_GrassBermuda_Masked_RGBA.png",
            "M_ValleyGrass_Bermuda",
            "/Game/Riverfront/Terrain/Foliage/grass_bermuda_01/grass_bermuda_01_prepared",
        ),
    ]
    for tex_name, tex_file, mat_name, mesh_path in jobs:
        if not tex_file.is_file():
            unreal.log_warning(f"MASKED_GRASS_FILE_MISSING {tex_file}")
            continue
        import_tex(tex_file, DEST, tex_name, srgb=True, comp=unreal.TextureCompressionSettings.TC_DEFAULT, wrap=False)
        tex_path = f"{DEST}/{tex_name}"
        tex_obj = EDITOR.load_asset(tex_path)
        if tex_obj is not None:
            tex_obj.set_editor_property("compression_no_alpha", False)
            EDITOR.save_loaded_asset(tex_obj, False)

        mat = get_or_create_asset(mat_name, DEST, unreal.Material, unreal.MaterialFactoryNew())
        GRAPH.delete_all_material_expressions(mat)
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
        mat.set_editor_property("two_sided", True)
        mat.set_editor_property("opacity_mask_clip_value", 0.33)
        mat.set_editor_property("used_with_instanced_static_meshes", True)
        mat.set_editor_property("used_with_nanite", True)

        tex_node = GRAPH.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -420, -40)
        tex_node.set_editor_property("parameter_name", "GrassRGBA")
        if tex_obj is not None:
            tex_node.set_editor_property("texture", tex_obj)

        rough = GRAPH.create_material_expression(mat, unreal.MaterialExpressionConstant, -160, 200)
        rough.set_editor_property("r", 0.62)
        ss_mul = GRAPH.create_material_expression(mat, unreal.MaterialExpressionMultiply, 40, 20)
        ss_amt = GRAPH.create_material_expression(mat, unreal.MaterialExpressionConstant, -160, 300)
        ss_amt.set_editor_property("r", 0.45)

        GRAPH.connect_material_expressions(tex_node, "RGB", ss_mul, "A")
        GRAPH.connect_material_expressions(ss_amt, "", ss_mul, "B")

        GRAPH.connect_material_property(tex_node, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
        GRAPH.connect_material_property(tex_node, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
        GRAPH.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
        GRAPH.connect_material_property(ss_mul, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)

        GRAPH.recompile_material(mat)
        EDITOR.save_loaded_asset(mat, False)

        mesh = EDITOR.load_asset(mesh_path)
        if mesh is not None:
            mesh.set_material(0, mat)
            EDITOR.save_loaded_asset(mesh, False)
            unreal.log(f"MASKED_GRASS_MAT_OK {mat_name} -> {mesh_path}")
        else:
            unreal.log_warning(f"MASKED_GRASS_MESH_MISSING {mesh_path}")


def build_cover_dirt_skirt_material() -> unreal.Material:
    """Deferred decal dust/dirt grounding skirt placed under sandbag walls and rubble piles
    so cover props feel pressed into the terrain with soft organic earth contact AO."""
    path = f"{DEST}/M_CoverProp_DirtSkirt"
    if EDITOR.does_asset_exist(path):
        EDITOR.delete_asset(path)
    mat = TOOLS.create_asset("M_CoverProp_DirtSkirt", DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)

    uv = GRAPH.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -780, 0)
    wp = GRAPH.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -780, 120)

    skirt = make_custom(
        mat, "Organic Cover Dirt Skirt (RGB=Albedo, A=Opacity)",
        ["UV", "WorldPos"],
        """
        struct FSkirt
        {
            float Hash(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
            float Noise(float2 p)
            {
                float2 i = floor(p), f = frac(p);
                f = f * f * (3.0 - 2.0 * f);
                return lerp(lerp(Hash(i), Hash(i + float2(1,0)), f.x),
                            lerp(Hash(i + float2(0,1)), Hash(i + float2(1,1)), f.x), f.y);
            }
        };
        FSkirt S;
        float2 d = abs(UV * 2.0 - 1.0) - float2(0.42, 0.58);
        float sdf = length(max(d, 0.0)) + min(max(d.x, d.y), 0.0);
        float n = S.Noise(WorldPos.xy / 280.0 + float2(3.1, -1.7)) * 0.55
                + S.Noise(WorldPos.xy / 110.0 - float2(5.4, 2.9)) * 0.30
                + S.Noise(WorldPos.xy / 45.0  + float2(1.9, 6.2)) * 0.15;
        float n2 = S.Noise(WorldPos.xy / 85.0 + float2(-2.3, 4.7));
        float core = 1.0 - smoothstep(-0.18, 0.14, sdf + (n - 0.5) * 0.16);
        float outerSkirt = (1.0 - smoothstep(0.02, 0.36, sdf + (n - 0.5) * 0.22)) * (0.55 + 0.45 * n2);
        float3 col = lerp(float3(0.11, 0.088, 0.064), float3(0.042, 0.034, 0.025), core * 0.78);
        float alpha = saturate(max(core * 0.84, outerSkirt * 0.52)) * (1.0 - smoothstep(0.22, 0.40, sdf));
        return float4(col, alpha);
        """,
        unreal.CustomMaterialOutputType.CMOT_FLOAT4, -360, 0,
    )
    GRAPH.connect_material_expressions(uv, "", skirt, "UV")
    GRAPH.connect_material_expressions(wp, "", skirt, "WorldPos")

    rgb = make_mask(mat, True, True, True, False, 40, -60)
    op = make_mask(mat, False, False, False, True, 40, 80)
    rough = GRAPH.create_material_expression(mat, unreal.MaterialExpressionConstant, 40, 180)
    rough.set_editor_property("r", 0.93)
    GRAPH.connect_material_expressions(skirt, "", rgb, "")
    GRAPH.connect_material_expressions(skirt, "", op, "")
    GRAPH.connect_material_property(rgb, "", unreal.MaterialProperty.MP_BASE_COLOR)
    GRAPH.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY)
    GRAPH.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)

    GRAPH.recompile_material(mat)
    EDITOR.save_loaded_asset(mat, False)
    unreal.log("COVER_SKIRT_MAT_OK M_CoverProp_DirtSkirt")
    return mat


def create_pcg_graph() -> None:
    try:
        graph = get_or_create_asset("PCG_BiomeNature", DEST, unreal.PCGGraph, unreal.PCGGraphFactory())
        EDITOR.save_loaded_asset(graph, False)
        unreal.log(f"TERRAIN_PCG_OK {graph.get_path_name()}")
    except Exception as exc:
        unreal.log_warning(f"PCG graph creation skipped: {exc}")


def main() -> None:
    ensure_dir(DEST)
    import_core_textures()
    photo_tex = import_photogrammetry_textures()
    imported_models = import_photogrammetry_models()
    crater_mesh = import_heavy_crater_mesh()
    phys_mats = create_phys_mats()
    rvt_mat, rvt_h = create_rvts()
    mpc = create_mpc()
    lgt = create_grass_type(imported_models)
    master = build_landscape_master(photo_tex, phys_mats, mpc, lgt)
    create_biome_instances(master)
    build_single_layer_water(rvt_h)
    build_rvt_rock_material(photo_tex, rvt_mat, rvt_h, crater_mesh)
    build_pom_crater_material()
    build_cover_dirt_skirt_material()
    build_masked_grass_materials()
    create_pcg_graph()
    unreal.log("ALL_TERRAIN_ASSETS_COMPLETE")


if __name__ == "__main__":
    main()
