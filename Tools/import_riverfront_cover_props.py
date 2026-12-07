"""Import Riverfront cover & concealment 3D props and build M_CamoNet & M_SmokePlume materials.

Run with:
  UnrealEditor-Cmd.exe ModernCombatRTS.uproject -run=pythonscript -script=Tools/import_riverfront_cover_props.py

Also supports standalone texture preview outside Unreal:
  python Tools/import_riverfront_cover_props.py --generate-textures-only
"""

from __future__ import annotations

import math
import random
import struct
import sys
import zlib
from pathlib import Path

COVER_DEST = "/Game/Riverfront/CoverProps"
FX_DEST = "/Game/Riverfront/Effects"
TREE_MAT_LEAVES = "/Game/Riverfront/Foliage/SM_RiverfrontTree/Materials/tree_small_02_leaves"
TREE_MAT_TRUNK = "/Game/Riverfront/Foliage/SM_RiverfrontTree/Materials/tree_small_02_trunk"

MESH_NAMES = (
    "SM_Wreck_Hilux",
    "SM_Wreck_T72",
    "SM_Wreck_BMP2",
    "SM_CamoNet",
    "SM_DenseBrush",
    "SM_Cornfield",
    "SM_SandbagEmplacement",
    "SM_SandbagDamaged",
    "SM_SandbagDestroyed",
)


# =============================================================================
# Pure-Python Stdlib Procedural RGBA PNG Generators (Zero External Dependencies)
# =============================================================================

def _write_png_rgba(path: Path, width: int, height: int, rgba_bytes: bytes) -> None:
    """Write an uncompressed-filter 8-bit RGBA PNG using only Python stdlib (zlib + struct)."""
    path.parent.mkdir(parents=True, exist_ok=True)
    stride = width * 4
    raw = bytearray()
    for y in range(height):
        raw.append(0)  # Filter type 0 (None)
        row_start = y * stride
        raw.extend(rgba_bytes[row_start : row_start + stride])

    def chunk(tag: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    png = (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", zlib.compress(bytes(raw), level=6))
        + chunk(b"IEND", b"")
    )
    path.write_bytes(png)


def _make_periodic_grid(freq: int, seed: int) -> list[list[float]]:
    rng = random.Random(seed)
    return [[rng.random() for _ in range(freq)] for _ in range(freq)]


def _sample_periodic(grid: list[list[float]], freq: int, u: float, v: float) -> float:
    x = (u % 1.0) * freq
    y = (v % 1.0) * freq
    x0 = int(x) % freq
    y0 = int(y) % freq
    x1 = (x0 + 1) % freq
    y1 = (y0 + 1) % freq
    fx = x - int(x)
    fy = y - int(y)
    sx = fx * fx * (3.0 - 2.0 * fx)
    sy = fy * fy * (3.0 - 2.0 * fy)
    row0 = grid[y0]
    row1 = grid[y1]
    top = row0[x0] * (1.0 - sx) + row0[x1] * sx
    bot = row1[x0] * (1.0 - sx) + row1[x1] * sx
    return top * (1.0 - sy) + bot * sy


def _make_fbm_sampler(freqs: tuple[int, ...], weights: tuple[float, ...], seed: int):
    layers = [(_make_periodic_grid(f, seed + i * 97), f, w) for i, (f, w) in enumerate(zip(freqs, weights))]
    inv_w = 1.0 / sum(weights)

    def sample(u: float, v: float) -> float:
        acc = 0.0
        for g, f, w in layers:
            acc += _sample_periodic(g, f, u, v) * w
        return acc * inv_w

    return sample


def generate_camo_net_scrim_png(out_path: Path, size: int = 512) -> float:
    """Generate 512x512 RGBA perforated sheer military camo scrim (~45% open holes)."""
    warp_x = _make_fbm_sampler((4, 8, 16), (0.55, 0.30, 0.15), 1101)
    warp_y = _make_fbm_sampler((4, 8, 16), (0.55, 0.30, 0.15), 1102)
    scrim_n = _make_fbm_sampler((6, 12, 24), (0.45, 0.35, 0.20), 1103)
    camo_n1 = _make_fbm_sampler((4, 8, 16), (0.55, 0.30, 0.15), 1104)
    camo_n2 = _make_fbm_sampler((5, 10, 20), (0.55, 0.30, 0.15), 1105)
    micro_g = _make_periodic_grid(48, 1106)

    buf = bytearray(size * size * 4)
    inv_sz = 1.0 / size
    tau = math.tau
    open_count = 0
    idx = 0

    for py in range(size):
        yy = py * inv_sz
        for px in range(size):
            xx = px * inv_sz
            u = xx + (warp_x(xx, yy) - 0.5) * 0.055
            v = yy + (warp_y(xx, yy) - 0.5) * 0.055

            # Braided diamond backing mesh (14x14 diamonds per tile)
            d1 = abs(((u + v) * 14.0) % 1.0 - 0.5)
            d2 = abs(((u - v) * 14.0) % 1.0 - 0.5)
            is_twine = (d1 < 0.072) or (d2 < 0.072)

            # Organic incised camo-scrim leaf garlands (~45% open sheer perforations!)
            cut_wave = (
                math.sin((u * 10.0 + v * 6.0) * tau) * 0.22
                + math.cos((u * 6.0 - v * 12.0) * tau) * 0.18
            )
            is_scrim = (scrim_n(u, v) + cut_wave * 0.35) > 0.545

            if is_scrim or is_twine:
                a = 255
            else:
                a = 0
                open_count += 1

            c1 = camo_n1(xx, yy)
            c2 = camo_n2(xx, yy)
            if c2 > 0.62:
                r, g, b = 138.0, 124.0, 86.0   # arid tan
            elif c1 < 0.42:
                r, g, b = 42.0, 54.0, 32.0     # deep woodland green
            elif c1 > 0.56 and c2 < 0.42:
                r, g, b = 88.0, 72.0, 48.0     # bark brown
            else:
                r, g, b = 76.0, 90.0, 52.0     # military olive

            if is_twine and not is_scrim:
                r *= 0.68
                g *= 0.68
                b *= 0.68

            m = 0.88 + 0.24 * _sample_periodic(micro_g, 48, xx, yy)
            buf[idx] = max(0, min(255, int(r * m)))
            buf[idx + 1] = max(0, min(255, int(g * m)))
            buf[idx + 2] = max(0, min(255, int(b * m)))
            buf[idx + 3] = a
            idx += 4

    _write_png_rgba(out_path, size, size, bytes(buf))
    return open_count / (size * size)


def generate_smoke_plume_png(out_path: Path, size: int = 256) -> None:
    """Generate 256x256 RGBA soft radial cloudy smoke puff with FBM billowing edges."""
    fbm_edge = _make_fbm_sampler((3, 6, 12, 24), (0.45, 0.30, 0.17, 0.08), 2201)
    fbm_billow = _make_fbm_sampler((4, 8, 16, 32), (0.42, 0.30, 0.18, 0.10), 2202)

    buf = bytearray(size * size * 4)
    inv_sz = 1.0 / (size - 1)
    idx = 0

    for py in range(size):
        v = py * inv_sz
        dy = (v - 0.5) * 2.0
        for px in range(size):
            u = px * inv_sz
            dx = (u - 0.5) * 2.0
            dist = math.hypot(dx, dy)

            # Soft Gaussian core perturbed by organic FBM billow clouds, guaranteed 0 at border
            cloud_edge = fbm_edge(u, v)
            billow = fbm_billow(u, v)
            radial_mask = max(0.0, 1.0 - dist)
            radial_soft = radial_mask * radial_mask * (3.0 - 2.0 * radial_mask)

            # Modulate radius organically so puff edges look genuinely billowy, not a plain circle
            eff_r = dist + (cloud_edge - 0.5) * 0.36
            gauss = math.exp(-max(0.0, eff_r) * max(0.0, eff_r) * 3.15)
            alpha = max(0.0, min(1.0, gauss * (0.74 + 0.42 * billow) * min(1.0, radial_soft * 2.6)))
            if dist >= 0.985:
                alpha = 0.0

            # Subtle top-lit volumetric smoke shading inside the puff (never harsh or dark!)
            top_light = 0.5 - dy * 0.35
            lum = 198.0 + 46.0 * (0.55 * billow + 0.45 * max(0.0, min(1.0, top_light)))
            r = max(0, min(255, int(lum * 1.00)))
            g = max(0, min(255, int(lum * 1.01)))
            b = max(0, min(255, int(lum * 0.99)))

            buf[idx] = r
            buf[idx + 1] = g
            buf[idx + 2] = b
            buf[idx + 3] = max(0, min(255, int(alpha * 255.0)))
            idx += 4

    _write_png_rgba(out_path, size, size, bytes(buf))


# =============================================================================
# Unreal Engine 5.8 Asset Import & Material Builders
# =============================================================================

def _import_texture(tools, editor, src_png: Path, dest_dir: str, asset_name: str, clamp: bool = False):
    if not editor.does_directory_exist(dest_dir):
        editor.make_directory(dest_dir)
    task = unreal.AssetImportTask()
    task.filename = str(src_png)
    task.destination_path = dest_dir
    task.destination_name = asset_name
    task.automated = True
    task.replace_existing = True
    task.save = True
    tools.import_asset_tasks([task])

    tex = editor.load_asset(f"{dest_dir}/{asset_name}")
    if not tex:
        raise RuntimeError(f"Failed to import texture {dest_dir}/{asset_name} from {src_png}")
    if clamp:
        tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
        tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    else:
        tex.set_editor_property("address_x", unreal.TextureAddress.TA_WRAP)
        tex.set_editor_property("address_y", unreal.TextureAddress.TA_WRAP)
    tex.set_editor_property("never_stream", True)
    editor.save_loaded_asset(tex, False)
    return tex


def _enable_material_usages(graph, mat) -> None:
    usages = (
        unreal.MaterialUsage.MATUSAGE_NANITE,
        unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES,
    )
    if isinstance(mat, unreal.MaterialInstanceConstant):
        for usage in usages:
            try:
                graph.set_material_usage_override(mat, usage, True, True)
            except Exception:
                pass
        graph.update_material_instance(mat)
    elif isinstance(mat, unreal.Material):
        for usage in usages:
            try:
                graph.set_base_material_usage(mat, usage)
            except Exception:
                pass
        graph.recompile_material(mat)


def build_camo_net_material(tools, editor, graph, tex_dir: Path):
    """Generate T_CamoNetScrim (512x512 RGBA) and build masked two-sided /Game/Riverfront/CoverProps/M_CamoNet."""
    scrim_png = tex_dir / "T_CamoNetScrim.png"
    open_frac = generate_camo_net_scrim_png(scrim_png, size=512)
    unreal.log(f"Generated {scrim_png} (open_perforations={open_frac:.1%})")

    scrim_tex = _import_texture(tools, editor, scrim_png, COVER_DEST, "T_CamoNetScrim", clamp=False)

    mat_path = f"{COVER_DEST}/M_CamoNet"
    if editor.does_asset_exist(mat_path):
        editor.delete_asset(mat_path)
    mat = tools.create_asset("M_CamoNet", COVER_DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("opacity_mask_clip_value", 0.45)

    tex_node = graph.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -420, -40)
    tex_node.set_editor_property("texture", scrim_tex)

    rough_const = graph.create_material_expression(mat, unreal.MaterialExpressionConstant, -260, 180)
    rough_const.set_editor_property("r", 0.88)

    links = [
        ("tex->BaseColor", graph.connect_material_property(tex_node, "", unreal.MaterialProperty.MP_BASE_COLOR)),
        ("tex.A->OpacityMask", graph.connect_material_property(tex_node, "A", unreal.MaterialProperty.MP_OPACITY_MASK)),
        ("rough->Roughness", graph.connect_material_property(rough_const, "", unreal.MaterialProperty.MP_ROUGHNESS)),
    ]
    failed = [n for n, ok in links if not ok]
    if failed:
        raise RuntimeError(f"Failed M_CamoNet material links: {failed}")

    _enable_material_usages(graph, mat)
    editor.save_loaded_asset(mat, False)
    unreal.log(f"COVER_PROP_MATERIAL_SAVED {mat.get_path_name()}")
    return mat


def build_smoke_plume_material(tools, editor, graph, tex_dir: Path):
    """Generate T_SmokePlume (256x256 RGBA) and build translucent /Game/Riverfront/Effects/M_SmokePlume."""
    smoke_png = tex_dir / "T_SmokePlume.png"
    generate_smoke_plume_png(smoke_png, size=256)
    unreal.log(f"Generated {smoke_png}")

    smoke_tex = _import_texture(tools, editor, smoke_png, FX_DEST, "T_SmokePlume", clamp=True)

    mat_path = f"{FX_DEST}/M_SmokePlume"
    if editor.does_asset_exist(mat_path):
        editor.delete_asset(mat_path)
    mat = tools.create_asset("M_SmokePlume", FX_DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided", True)

    tex_node = graph.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -620, -40)
    tex_node.set_editor_property("texture", smoke_tex)

    tint_param = graph.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -620, -240)
    tint_param.set_editor_property("parameter_name", "Tint")
    tint_param.set_editor_property("default_value", unreal.LinearColor(0.84, 0.86, 0.84, 1.0))

    opacity_param = graph.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -620, 220)
    opacity_param.set_editor_property("parameter_name", "Opacity")
    opacity_param.set_editor_property("default_value", 0.55)

    col_mul = graph.create_material_expression(mat, unreal.MaterialExpressionMultiply, -320, -140)
    emissive_mul = graph.create_material_expression(mat, unreal.MaterialExpressionMultiply, -120, -20)
    emissive_mul.set_editor_property("const_b", 0.24)  # Subtle ambient lift so smoke never turns black in shadow

    op_mul = graph.create_material_expression(mat, unreal.MaterialExpressionMultiply, -320, 180)
    depth_fade = graph.create_material_expression(mat, unreal.MaterialExpressionDepthFade, -100, 180)
    depth_fade.set_editor_property("fade_distance_default", 24.0)

    rough_const = graph.create_material_expression(mat, unreal.MaterialExpressionConstant, -320, 40)
    rough_const.set_editor_property("r", 0.98)

    links = [
        ("tex->col_mul.A", graph.connect_material_expressions(tex_node, "", col_mul, "A")),
        ("tint->col_mul.B", graph.connect_material_expressions(tint_param, "", col_mul, "B")),
        ("col_mul->BaseColor", graph.connect_material_property(col_mul, "", unreal.MaterialProperty.MP_BASE_COLOR)),
        ("col_mul->emissive_mul.A", graph.connect_material_expressions(col_mul, "", emissive_mul, "A")),
        ("emissive_mul->Emissive", graph.connect_material_property(emissive_mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)),
        ("rough->Roughness", graph.connect_material_property(rough_const, "", unreal.MaterialProperty.MP_ROUGHNESS)),
        ("tex.A->op_mul.A", graph.connect_material_expressions(tex_node, "A", op_mul, "A")),
        ("opacity->op_mul.B", graph.connect_material_expressions(opacity_param, "", op_mul, "B")),
        ("op_mul->depth_fade.Opacity", graph.connect_material_expressions(op_mul, "", depth_fade, "Opacity")),
        ("depth_fade->Opacity", graph.connect_material_property(depth_fade, "", unreal.MaterialProperty.MP_OPACITY)),
    ]
    failed = [n for n, ok in links if not ok]
    if failed:
        raise RuntimeError(f"Failed M_SmokePlume material links: {failed}")

    graph.recompile_material(mat)
    editor.save_loaded_asset(mat, False)
    unreal.log(f"SMOKE_PLUME_MATERIAL_SAVED {mat.get_path_name()}")
    return mat


def build_sandbag_pbr_materials(tools, editor, graph, tex_dir: Path) -> dict[str, object]:
    """Import woven burlap & timber PBR textures and build guaranteed-textured UE materials for sandbags."""
    def import_tex(name: str, is_normal: bool = False):
        tex = _import_texture(tools, editor, tex_dir / f"{name}.png", COVER_DEST, name, clamp=False)
        if is_normal:
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("srgb", False)
            editor.save_loaded_asset(tex, False)
        return tex

    t_burlap = import_tex("T_Sandbag_Burlap_Base", False)
    t_burlap_dark = import_tex("T_Sandbag_BurlapDark_Base", False)
    t_burlap_warm = import_tex("T_Sandbag_BurlapWarm_Base", False)
    t_burlap_norm = import_tex("T_Sandbag_Burlap_Normal", True)
    t_timber = import_tex("T_Sandbag_Timber_Base", False)
    t_timber_norm = import_tex("T_Sandbag_Timber_Normal", True)

    def make_mat(mat_name: str, base_tex, norm_tex, rough: float):
        mat_path = f"{COVER_DEST}/{mat_name}"
        if editor.does_asset_exist(mat_path):
            editor.delete_asset(mat_path)
        mat = tools.create_asset(mat_name, COVER_DEST, unreal.Material, unreal.MaterialFactoryNew())
        if not mat:
            raise RuntimeError(f"Failed to create {mat_path}")
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
        mat.set_editor_property("two_sided", False)
        _enable_material_usages(graph, mat)
        graph.delete_all_material_expressions(mat)

        base_node = graph.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -420, -140)
        base_node.set_editor_property("texture", base_tex)
        graph.connect_material_property(base_node, "", unreal.MaterialProperty.MP_BASE_COLOR)

        rough_node = graph.create_material_expression(mat, unreal.MaterialExpressionConstant, -260, 40)
        rough_node.set_editor_property("r", rough)
        graph.connect_material_property(rough_node, "", unreal.MaterialProperty.MP_ROUGHNESS)

        if norm_tex is not None:
            norm_node = graph.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -420, 180)
            norm_node.set_editor_property("texture", norm_tex)
            norm_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
            graph.connect_material_property(norm_node, "", unreal.MaterialProperty.MP_NORMAL)

        graph.recompile_material(mat)
        editor.save_loaded_asset(mat, False)
        unreal.log(f"SANDBAG_MATERIAL_SAVED {mat.get_path_name()}")
        return mat

    return {
        "m_sandbag_burlapdark": make_mat("M_Sandbag_BurlapDark", t_burlap_dark, t_burlap_norm, 0.95),
        "m_sandbag_burlapwarm": make_mat("M_Sandbag_BurlapWarm", t_burlap_warm, t_burlap_norm, 0.93),
        "m_sandbag_burlap": make_mat("M_Sandbag_Burlap", t_burlap, t_burlap_norm, 0.94),
        "m_sandbag_timber": make_mat("M_Sandbag_Timber", t_timber, t_timber_norm, 0.88),
    }


def import_cover_static_mesh(tools, editor, graph, glb_path: Path, dest_dir: str, slot_remaps: dict[str, object] | None = None):
    if not glb_path.is_file():
        raise FileNotFoundError(f"Missing cover prop GLB: {glb_path}")

    pipeline = unreal.InterchangeGenericAssetsPipeline()
    pipeline.common_meshes_properties.recompute_normals = False
    pipeline.mesh_pipeline.create_physics_asset = False
    pipeline.mesh_pipeline.combine_static_meshes_behavior = unreal.InterchangeCombineStaticMeshesBehavior.ALL
    stack = unreal.InterchangePipelineStackOverride()
    stack.override_pipelines = [unreal.SoftObjectPath(pipeline.get_path_name())]

    task = unreal.AssetImportTask()
    task.filename = str(glb_path)
    task.destination_path = dest_dir
    task.destination_name = glb_path.stem
    task.automated = True
    task.replace_existing = True
    task.options = stack
    tools.import_asset_tasks([task])

    matches = [obj for obj in task.get_objects() if isinstance(obj, unreal.StaticMesh)]
    if len(matches) != 1:
        raise RuntimeError(f"{glb_path}: expected 1 StaticMesh, got {matches} (all={task.get_objects()})")
    mesh = matches[0]

    target = f"{dest_dir}/{glb_path.stem}"
    if mesh.get_path_name().split(".")[0] != target:
        if editor.does_asset_exist(target):
            editor.delete_asset(target)
        if not editor.rename_loaded_asset(mesh, target):
            raise RuntimeError(f"Could not rename {mesh.get_path_name()} to {target}")

    # Remap designated slots and ensure Nanite + ISM usage on every material slot
    static_materials = mesh.get_editor_property("static_materials")
    remapped_count = 0
    for idx, slot in enumerate(static_materials):
        slot_name = str(slot.get_editor_property("material_slot_name"))
        imported_name = str(slot.get_editor_property("imported_material_slot_name"))
        surface = slot.get_editor_property("material_interface")
        surf_name = surface.get_name() if surface else ""
        haystack = f"{slot_name} {imported_name} {surf_name}".lower()

        if slot_remaps:
            for key, replacement_mat in slot_remaps.items():
                if key.lower() in haystack and replacement_mat is not None:
                    mesh.set_material(idx, replacement_mat)
                    surface = replacement_mat
                    remapped_count += 1
                    unreal.log(f"  Remapped {glb_path.stem} slot[{idx}] ({slot_name}) -> {replacement_mat.get_path_name()}")
                    break

        if surface is not None:
            _enable_material_usages(graph, surface)
            editor.save_loaded_asset(surface, False)

    editor.save_loaded_asset(mesh, False)
    bb = mesh.get_bounding_box()
    sz = bb.max - bb.min
    unreal.log(
        f"COVER_PROP_IMPORTED {mesh.get_path_name()} size=({sz.x:.1f}, {sz.y:.1f}, {sz.z:.1f}) cm "
        f"minZ={bb.min.z:.1f} slots={len(static_materials)} remapped={remapped_count}"
    )
    return mesh


def main() -> None:
    if "--generate-textures-only" in sys.argv:
        root = Path(__file__).resolve().parents[1]
        out_dir = root / "Intermediate/RiverfrontSources/CoverProps"
        open_frac = generate_camo_net_scrim_png(out_dir / "T_CamoNetScrim.png", size=512)
        generate_smoke_plume_png(out_dir / "T_SmokePlume.png", size=256)
        print(f"Generated standalone textures in {out_dir} (T_CamoNetScrim open_holes={open_frac:.1%})")
        return

    global unreal
    import unreal as _unreal
    unreal = _unreal

    root = Path(unreal.Paths.project_dir()).resolve()
    source_dir = root / "SourceAssets/Riverfront/CoverProps"
    tex_staging = root / "Intermediate/RiverfrontSources/CoverProps"
    editor = unreal.EditorAssetLibrary
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    graph = unreal.MaterialEditingLibrary

    if not editor.does_directory_exist(COVER_DEST):
        editor.make_directory(COVER_DEST)
    if not editor.does_directory_exist(FX_DEST):
        editor.make_directory(FX_DEST)

    # 1. Build procedural sheer camo-netting material & radial smoke plume material
    m_camo_net = build_camo_net_material(tools, editor, graph, tex_staging)
    build_smoke_plume_material(tools, editor, graph, tex_staging)

    # 2. Load existing photorealistic RiverfrontTree materials for SM_DenseBrush
    m_tree_leaves = editor.load_asset(TREE_MAT_LEAVES)
    m_tree_trunk = editor.load_asset(TREE_MAT_TRUNK)
    if not m_tree_leaves or not m_tree_trunk:
        raise RuntimeError(
            f"Missing RiverfrontTree foliage materials ({TREE_MAT_LEAVES}, {TREE_MAT_TRUNK}). "
            "Run Tools/import_riverfront_tree.py first."
        )

    # 2b. Build guaranteed PBR woven burlap & timber materials for sandbag emplacements
    sandbag_remaps = build_sandbag_pbr_materials(tools, editor, graph, source_dir / "Textures")

    # 3. Import all cover & concealment GLB static meshes with targeted material slot remapping
    remaps_by_mesh = {
        "SM_CamoNet": {
            "m_camonet_scrim": m_camo_net,
        },
        "SM_DenseBrush": {
            "m_brushleaves": m_tree_leaves,
            "m_brushbark": m_tree_trunk,
        },
        "SM_SandbagEmplacement": sandbag_remaps,
        "SM_SandbagDamaged": sandbag_remaps,
        "SM_SandbagDestroyed": sandbag_remaps,
    }

    for mesh_name in MESH_NAMES:
        import_cover_static_mesh(
            tools,
            editor,
            graph,
            source_dir / f"{mesh_name}.glb",
            COVER_DEST,
            slot_remaps=remaps_by_mesh.get(mesh_name),
        )

    # 4. Save all generated/imported assets cleanly
    editor.save_directory(COVER_DEST, only_if_is_dirty=False, recursive=True)
    editor.save_directory(FX_DEST, only_if_is_dirty=False, recursive=True)
    unreal.log("Riverfront cover & concealment props + M_CamoNet + M_SmokePlume import complete.")


if __name__ == "__main__":
    main()
