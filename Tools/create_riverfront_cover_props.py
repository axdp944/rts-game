"""Generate 6 high-detail cover & concealment 3D static meshes for Modern Combat RTS (Riverfront).

Run with the project's pre-installed Blender Python interpreter:
  Intermediate\\ApacheArtPython\\Scripts\\python.exe Tools\\create_riverfront_cover_props.py

Canonical coordinates (matching ARiverfrontEnvironment::AddSandboxCover / AddSandboxConcealment):
  - Metres, Z-up, origin at bottom-center (0, 0, 0) with exact ground contact Z = 0.
  - Length along local Y (-Len/2 .. +Len/2, +Y = front), width/thickness along local X.
  - Exports single-mesh GLBs + editable .blend scenes to SourceAssets/Riverfront/CoverProps/
    and two-angle studio review PNGs to ReferenceArchive/Riverfront/CoverProps/studio-reviews/.
"""

import argparse
import hashlib
import json
import math
import random
import sys
from pathlib import Path

import bpy
import numpy as np
from mathutils import Euler, Matrix, Vector
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "SourceAssets/Riverfront/CoverProps"
TEX_DIR = ASSETS / "Textures"
REVIEW = ROOT / "ReferenceArchive/Riverfront/CoverProps/studio-reviews"
TREE_TEX_DIR = ROOT / "Intermediate/RiverfrontSources/Tree/textures"


# =============================================================================
# Procedural PBR Texture Generation (packed into GLBs for UE5 & Cycles parity)
# =============================================================================

def _tile_noise(size: int, freq: int, seed: int) -> np.ndarray:
    """Periodic bilinear value noise in [0, 1] of shape (size, size)."""
    rng = np.random.default_rng(seed)
    grid = rng.random((freq, freq), dtype=np.float32)
    coords = np.linspace(0.0, freq, size, endpoint=False, dtype=np.float32)
    ix = np.floor(coords).astype(np.int32)
    fx = coords - ix
    sx = fx * fx * (3.0 - 2.0 * fx)
    ix1 = (ix + 1) % freq

    g00 = grid[ix[:, None], ix[None, :]]
    g10 = grid[ix1[:, None], ix[None, :]]
    g01 = grid[ix[:, None], ix1[None, :]]
    g11 = grid[ix1[:, None], ix1[None, :]]
    top = g00 * (1.0 - sx[None, :]) + g01 * sx[None, :]
    bot = g10 * (1.0 - sx[None, :]) + g11 * sx[None, :]
    return top * (1.0 - sx[:, None]) + bot * sx[:, None]


def _fbm(size: int, freqs, weights, seed: int) -> np.ndarray:
    acc = np.zeros((size, size), dtype=np.float32)
    wsum = 0.0
    for i, (f, w) in enumerate(zip(freqs, weights)):
        acc += _tile_noise(size, f, seed + i * 97) * w
        wsum += w
    return acc / max(wsum, 1e-6)


def _save_rgba(path: Path, arr: np.ndarray) -> Path:
    img = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), mode="RGBA")
    img.save(path)
    return path


def generate_textures() -> dict[str, Path]:
    """Generate crisp tiled PBR albedo/alpha textures for cover & concealment props."""
    TEX_DIR.mkdir(parents=True, exist_ok=True)
    paths: dict[str, Path] = {}
    sz = 512

    # 1. Scorched faded desert-white/tan Hilux paint with realistic weathered rust & soot streaks
    n_base = _fbm(sz, (6, 12, 24, 48), (0.42, 0.30, 0.18, 0.10), 101)
    n_rust = _fbm(sz, (8, 18, 36, 64), (0.36, 0.32, 0.20, 0.12), 202)
    n_soot = _fbm(sz, (5, 12, 26, 52), (0.44, 0.32, 0.16, 0.08), 303)
    n_streak = _tile_noise(sz, 24, 404)
    streak_v = np.mean(n_streak, axis=0, keepdims=True) * 0.50 + _tile_noise(sz, 48, 405) * 0.50

    paint_lo = np.array([158.0, 150.0, 134.0], dtype=np.float32)
    paint_hi = np.array([194.0, 186.0, 168.0], dtype=np.float32)
    rgb = paint_lo + (paint_hi - paint_lo) * n_base[..., None]

    # Fine oxidized rust patches & blisters
    rust_mask = np.clip((n_rust - 0.58) * 3.8, 0.0, 0.85)
    rust_col = np.array([104.0, 52.0, 28.0], dtype=np.float32) * (0.76 + 0.36 * n_base[..., None])
    rgb = rgb * (1.0 - rust_mask[..., None]) + rust_col * rust_mask[..., None]

    # Scorched carbon soot plumes
    soot_mask = np.clip((n_soot * 0.72 + streak_v * 0.28 - 0.57) * 3.2, 0.0, 0.82)
    soot_col = np.array([30.0, 28.0, 27.0], dtype=np.float32)
    rgb = rgb * (1.0 - soot_mask[..., None]) + soot_col * soot_mask[..., None]
    rgba = np.concatenate([rgb, np.full((sz, sz, 1), 255.0, dtype=np.float32)], axis=-1)
    paths["hilux_paint"] = _save_rgba(TEX_DIR / "T_Hilux_ScorchedPaint.png", rgba)

    # 2. Scorched Soviet 4BO dark olive-drab armor steel (authentic gritty paint + subtle rust + blast soot)
    n1 = _fbm(sz, (6, 14, 28, 56), (0.40, 0.30, 0.18, 0.12), 501)
    n2 = _fbm(sz, (10, 22, 44, 64), (0.34, 0.32, 0.22, 0.12), 602)
    n3 = _fbm(sz, (5, 12, 24, 48), (0.46, 0.30, 0.16, 0.08), 703)
    olive_lo = np.array([58.0, 65.0, 42.0], dtype=np.float32)
    olive_hi = np.array([86.0, 92.0, 58.0], dtype=np.float32)
    rgb = olive_lo + (olive_hi - olive_lo) * n1[..., None]

    # Subtle oxidized rust corrosion blooms (less blotchy, more realistic heat-oxidized steel)
    rust_m = np.clip((n2 - 0.63) * 3.4, 0.0, 0.76)
    rust_c = np.array([98.0, 48.0, 25.0], dtype=np.float32) * (0.74 + 0.40 * n1[..., None])
    rgb = rgb * (1.0 - rust_m[..., None]) + rust_c * rust_m[..., None]

    # Heavy dark carbon soot & scorch streaks
    soot_m = np.clip((n3 - 0.56) * 3.2, 0.0, 0.78)
    soot_c = np.array([25.0, 25.0, 24.0], dtype=np.float32)
    rgb = rgb * (1.0 - soot_m[..., None]) + soot_c * soot_m[..., None]
    rgba = np.concatenate([rgb, np.full((sz, sz, 1), 255.0, dtype=np.float32)], axis=-1)
    paths["soviet_olive"] = _save_rgba(TEX_DIR / "T_Soviet_ScorchedOlive.png", rgba)

    # 3. Oxidized burnt rust / dark steel (tracks, interiors, engine, gun mount)
    nr = _fbm(sz, (6, 12, 24, 48), (0.38, 0.30, 0.20, 0.12), 801)
    ns = _fbm(sz, (4, 10, 20), (0.45, 0.35, 0.20), 802)
    iron = np.array([46.0, 44.0, 42.0], dtype=np.float32)
    rust = np.array([124.0, 56.0, 26.0], dtype=np.float32)
    rgb = iron + (rust - iron) * np.clip((nr - 0.32) * 1.9, 0.0, 1.0)[..., None]
    rgb *= (0.62 + 0.55 * ns[..., None])
    rgba = np.concatenate([rgb, np.full((sz, sz, 1), 255.0, dtype=np.float32)], axis=-1)
    paths["burnt_rust"] = _save_rgba(TEX_DIR / "T_BurntRust_Metal.png", rgba)

    # 4. Charred dusty tire rubber & track pads
    nt = _fbm(sz, (8, 16, 32, 64), (0.35, 0.30, 0.20, 0.15), 901)
    rgb = np.array([32.0, 31.0, 29.0], dtype=np.float32) + np.array([38.0, 35.0, 30.0], dtype=np.float32) * nt[..., None]
    rgba = np.concatenate([rgb, np.full((sz, sz, 1), 255.0, dtype=np.float32)], axis=-1)
    paths["charred_rubber"] = _save_rgba(TEX_DIR / "T_CharredRubber.png", rgba)

    # 5. Perforated sheer military camouflage netting scrim (512x512 RGBA, ~45% open holes!)
    yy, xx = np.mgrid[0:sz, 0:sz].astype(np.float32) / sz
    # Warp coordinates organically so the diamond net & leafy scrim cutouts feel draped & scalloped
    wx = _fbm(sz, (4, 8, 16), (0.55, 0.30, 0.15), 1101) - 0.5
    wy = _fbm(sz, (4, 8, 16), (0.55, 0.30, 0.15), 1102) - 0.5
    u = xx + wx * 0.055
    v = yy + wy * 0.055

    # Underlying fine braided diamond mesh twine (14x14 diamonds per tile)
    d1 = np.abs(((u + v) * 14.0) % 1.0 - 0.5)
    d2 = np.abs(((u - v) * 14.0) % 1.0 - 0.5)
    twine = (d1 < 0.075) | (d2 < 0.075)

    # Organic incised military camo-scrim garland leaf strips (leaves ~45% open sheer holes)
    scrim_n = _fbm(sz, (6, 12, 24), (0.45, 0.35, 0.20), 1103)
    cut_wave = np.sin((u * 10.0 + v * 6.0) * math.tau) * 0.22 + np.cos((u * 6.0 - v * 12.0) * math.tau) * 0.18
    scrim_solid = (scrim_n + cut_wave * 0.35) > 0.535

    alpha_mask = (scrim_solid | twine).astype(np.float32)
    # Mottled military woodland/arid-olive camo palette
    camo_n1 = _fbm(sz, (4, 8, 16), (0.55, 0.30, 0.15), 1104)
    camo_n2 = _fbm(sz, (5, 10, 20), (0.55, 0.30, 0.15), 1105)
    c_olive = np.array([76.0, 90.0, 52.0], dtype=np.float32)
    c_dark = np.array([42.0, 54.0, 32.0], dtype=np.float32)
    c_tan = np.array([138.0, 124.0, 86.0], dtype=np.float32)
    c_brown = np.array([88.0, 72.0, 48.0], dtype=np.float32)
    rgb = np.where(camo_n1[..., None] < 0.42, c_dark, c_olive)
    rgb = np.where(camo_n2[..., None] > 0.62, c_tan, rgb)
    rgb = np.where((camo_n1[..., None] > 0.56) & (camo_n2[..., None] < 0.42), c_brown, rgb)
    # Slightly darker mesh cords where only twine is present
    twine_only = twine & (~scrim_solid)
    rgb = np.where(twine_only[..., None], rgb * 0.68, rgb)
    # Subtle micro texture variation
    micro = _tile_noise(sz, 48, 1106)
    rgb *= (0.88 + 0.24 * micro[..., None])
    rgba = np.concatenate([rgb, (alpha_mask * 255.0)[..., None]], axis=-1)
    paths["camo_scrim"] = _save_rgba(TEX_DIR / "T_CamoNetScrim.png", rgba)

    # 6. Cornfield leaf blade texture (longitudinal veins + sunlit olive-green -> dry tip)
    vv = np.linspace(0.0, 1.0, sz, dtype=np.float32)[:, None]  # row 0 = top (v=1 tip), row sz-1 = base (v=0)
    uu = np.linspace(0.0, 1.0, sz, dtype=np.float32)[None, :]
    v_along = 1.0 - vv  # 0 at stem base, 1 at blade tip
    veins = 0.5 + 0.5 * np.sin(uu * 46.0 * math.tau)
    midrib = np.exp(-((uu - 0.5) / 0.055) ** 2)
    nf = _fbm(sz, (6, 14, 28), (0.5, 0.3, 0.2), 1201)
    base_g = np.array([76.0, 108.0, 44.0], dtype=np.float32)
    mid_g = np.array([104.0, 134.0, 52.0], dtype=np.float32)
    tip_g = np.array([154.0, 148.0, 68.0], dtype=np.float32)
    t1 = np.clip(v_along * 1.35, 0.0, 1.0)[..., None]
    t2 = np.clip((v_along - 0.68) * 3.1, 0.0, 1.0)[..., None]
    rgb = base_g * (1.0 - t1) + mid_g * t1
    rgb = rgb * (1.0 - t2) + tip_g * t2
    rgb = rgb * (0.86 + 0.16 * veins[..., None] + 0.12 * (nf[..., None] - 0.5))
    # Pale yellow-green central midrib
    mid_col = np.array([156.0, 168.0, 96.0], dtype=np.float32)
    rgb = rgb * (1.0 - 0.45 * midrib[..., None]) + mid_col * (0.45 * midrib[..., None])
    rgba = np.concatenate([rgb, np.full((sz, sz, 1), 255.0, dtype=np.float32)], axis=-1)
    paths["corn_leaf"] = _save_rgba(TEX_DIR / "T_CornLeaf.png", rgba)

    # 7. Corn husk / golden stalk & tassel texture
    fibers = 0.5 + 0.5 * np.sin(uu * 64.0 * math.tau + _tile_noise(sz, 16, 1301) * 2.0)
    nh = _fbm(sz, (6, 16, 32), (0.5, 0.3, 0.2), 1302)
    husk_lo = np.array([162.0, 152.0, 94.0], dtype=np.float32)
    husk_hi = np.array([212.0, 198.0, 132.0], dtype=np.float32)
    rgb = husk_lo + (husk_hi - husk_lo) * (0.55 * nh + 0.45 * fibers)[..., None]
    rgba = np.concatenate([rgb, np.full((sz, sz, 1), 255.0, dtype=np.float32)], axis=-1)
    paths["corn_husk"] = _save_rgba(TEX_DIR / "T_CornHusk.png", rgba)

    # 8. Furrow dirt / dry rural soil for cornfield rows
    nd = _fbm(sz, (6, 16, 32, 64), (0.35, 0.30, 0.20, 0.15), 1401)
    soil_lo = np.array([68.0, 56.0, 42.0], dtype=np.float32)
    soil_hi = np.array([112.0, 94.0, 70.0], dtype=np.float32)
    rgb = soil_lo + (soil_hi - soil_lo) * nd[..., None]
    rgba = np.concatenate([rgb, np.full((sz, sz, 1), 255.0, dtype=np.float32)], axis=-1)
    paths["furrow_soil"] = _save_rgba(TEX_DIR / "T_FurrowSoil.png", rgba)

    return paths


# =============================================================================
# Core Blender Geometry, Material & UV Helpers
# =============================================================================

PARTS: list[bpy.types.Object] = []


def reset_scene():
    global PARTS
    bpy.ops.wm.read_factory_settings(use_empty=True)
    PARTS = []


def make_pbr_mat(
    name: str,
    color=(0.5, 0.5, 0.5),
    metal=0.0,
    rough=0.65,
    tex_path: Path | None = None,
    alpha_clip: bool = False,
    double_sided: bool = False,
) -> bpy.types.Material:
    m = bpy.data.materials.new(name)
    m.diffuse_color = (*color, 1.0)
    m.use_nodes = True
    if double_sided:
        m.use_backface_culling = False
    nodes = m.node_tree.nodes
    links = m.node_tree.links
    bsdf = nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (*color, 1.0)
    bsdf.inputs["Metallic"].default_value = metal
    bsdf.inputs["Roughness"].default_value = rough
    if tex_path is not None and tex_path.is_file():
        img = bpy.data.images.load(str(tex_path), check_existing=True)
        img.pack()
        tex = nodes.new("ShaderNodeTexImage")
        tex.image = img
        tex.location = (-360, 120)
        links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
        if alpha_clip:
            links.new(tex.outputs["Alpha"], bsdf.inputs["Alpha"])
            if hasattr(m, "blend_method"):
                m.blend_method = "CLIP"
            if hasattr(m, "alpha_threshold"):
                m.alpha_threshold = 0.45
    return m


def apply_box_uv(obj: bpy.types.Object, tile_m: float = 1.6):
    """Deterministic tri-planar box UV projection in world/object meters."""
    me = obj.data
    if not me.uv_layers:
        me.uv_layers.new(name="UVMap")
    uv_layer = me.uv_layers.active.data
    verts = me.vertices
    scale = 1.0 / max(tile_m, 1e-4)
    for poly in me.polygons:
        n = poly.normal
        ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
        for li in poly.loop_indices:
            co = verts[me.loops[li].vertex_index].co
            if az >= ax and az >= ay:
                u, v = co.x * scale, co.y * scale
            elif ax >= ay and ax >= az:
                u, v = co.y * scale, co.z * scale
            else:
                u, v = co.x * scale, co.z * scale
            uv_layer[li].uv = (u, v)


def _finalize(obj: bpy.types.Object, mat, bevel=0.0, smooth=False, auto_uv_tile=1.6):
    if mat is not None:
        obj.data.materials.append(mat)
    if auto_uv_tile is not None and not obj.data.uv_layers:
        apply_box_uv(obj, tile_m=auto_uv_tile)
    if bevel > 0.0:
        mod = obj.modifiers.new("Bevel", "BEVEL")
        mod.width = bevel
        mod.segments = 2
        mod.limit_method = "ANGLE"
    if smooth:
        for p in obj.data.polygons:
            p.use_smooth = True
    PARTS.append(obj)
    return obj


def add_mesh(name, verts, faces, mat, bevel=0.0, smooth=False, auto_uv_tile=1.6, fix_normals=True):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.update()
    obj = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(obj)
    if fix_normals:
        bpy.context.view_layer.objects.active = obj
        obj.select_set(True)
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.mesh.normals_make_consistent(inside=False)
        bpy.ops.object.mode_set(mode="OBJECT")
        obj.select_set(False)
    return _finalize(obj, mat, bevel=bevel, smooth=smooth, auto_uv_tile=auto_uv_tile)


def add_box(name, loc, dims, mat, rot=(0.0, 0.0, 0.0), bevel=0.015, tile=1.6):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=loc)
    obj = bpy.context.object
    obj.name = name
    obj.dimensions = dims
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    obj.rotation_euler = Euler(rot, "XYZ")
    obj.select_set(False)
    return _finalize(obj, mat, bevel=bevel, smooth=False, auto_uv_tile=tile)


def add_cyl(name, p0, p1, r1, mat, r2=None, sides=18, smooth=True, tile=1.4):
    a, b = Vector(p0), Vector(p1)
    delta = b - a
    if delta.length < 1e-5:
        return None
    if r2 is None or abs(r2 - r1) < 1e-5:
        bpy.ops.mesh.primitive_cylinder_add(
            vertices=sides, radius=r1, depth=delta.length, location=(a + b) * 0.5
        )
    else:
        bpy.ops.mesh.primitive_cone_add(
            vertices=sides, radius1=r1, radius2=r2, depth=delta.length, location=(a + b) * 0.5
        )
    obj = bpy.context.object
    obj.name = name
    obj.rotation_euler = delta.to_track_quat("Z", "Y").to_euler()
    obj.select_set(False)
    return _finalize(obj, mat, bevel=0.0, smooth=smooth, auto_uv_tile=tile)


def add_loft(name, rings, mat, cap_start=True, cap_end=True, smooth=True, tile=1.6):
    n = len(rings[0])
    verts = [p for ring in rings for p in ring]
    faces = []
    for r in range(len(rings) - 1):
        for i in range(n):
            j = (i + 1) % n
            faces.append((r * n + i, r * n + j, (r + 1) * n + j, (r + 1) * n + i))
    if cap_start:
        faces.append(list(range(n - 1, -1, -1)))
    if cap_end:
        base = (len(rings) - 1) * n
        faces.append([base + i for i in range(n)])
    return add_mesh(name, verts, faces, mat, smooth=smooth, auto_uv_tile=tile)


def add_extruded_poly_x(name, yz_pts, x_min, x_max, mat, bevel=0.015, smooth=False, tile=1.6):
    """Extrude a 2D (y, z) polygon profile along X from x_min to x_max."""
    n = len(yz_pts)
    verts = [(x_min, y, z) for (y, z) in yz_pts] + [(x_max, y, z) for (y, z) in yz_pts]
    faces = [list(range(n - 1, -1, -1)), [n + i for i in range(n)]]
    for i in range(n):
        j = (i + 1) % n
        faces.append((i, j, n + j, n + i))
    return add_mesh(name, verts, faces, mat, bevel=bevel, smooth=smooth, auto_uv_tile=tile)


def add_wheel(name, center, radius, width, tire_mat, rim_mat, sides=20, deflate=0.0, cant=(0.0, 0.0, 0.0)):
    """Build a realistic deflated/intact vehicle tire with recessed sidewall + visible dished steel rim."""
    # Recessed hollow tire profile (open inner bead ring so dished rim & hub are clearly visible!)
    x_stations = [
        (-width * 0.34, radius * 0.56),
        (-width * 0.50, radius * 0.62),
        (-width * 0.50, radius * 0.88),
        (-width * 0.38, radius * 1.00),
        (width * 0.38, radius * 1.00),
        (width * 0.50, radius * 0.88),
        (width * 0.50, radius * 0.62),
        (width * 0.34, radius * 0.56),
    ]
    rings = []
    for xs, rad in x_stations:
        ring = []
        for i in range(sides):
            ang = i * math.tau / sides
            ly = math.cos(ang) * rad
            lz = math.sin(ang) * rad
            if deflate > 0.0 and lz < -radius * (1.0 - deflate):
                lz = -radius * (1.0 - deflate)
                ly *= 1.0 + deflate * 0.22
            ring.append((xs, ly, lz))
        rings.append(ring)
    tire = add_loft(f"{name}_Tire", rings, tire_mat, cap_start=False, cap_end=False, smooth=True, tile=0.8)
    tire.location = center
    tire.rotation_euler = Euler(cant, "XYZ")

    # Recessed stamped steel dish rim sitting cleanly inside the tire bead opening!
    rim_rings = []
    for xs, rr in [
        (-width * 0.44, radius * 0.61),
        (-width * 0.30, radius * 0.50),
        (-width * 0.24, radius * 0.36),
        (width * 0.24, radius * 0.36),
        (width * 0.30, radius * 0.50),
        (width * 0.44, radius * 0.61),
    ]:
        rim_rings.append([(xs, math.cos(i * math.tau / 16) * rr, math.sin(i * math.tau / 16) * rr) for i in range(16)])
    rim_obj = add_loft(f"{name}_Rim", rim_rings, rim_mat, cap_start=True, cap_end=True, smooth=True, tile=0.7)
    rim_obj.location = center
    rim_obj.rotation_euler = Euler(cant, "XYZ")

    # Center axle hub cap extending cleanly proud of the dish center
    hub_rings = []
    for xs, rr in [
        (-width * 0.47, radius * 0.20),
        (-width * 0.42, radius * 0.24),
        (width * 0.42, radius * 0.24),
        (width * 0.47, radius * 0.20),
    ]:
        hub_rings.append([(xs, math.cos(i * math.tau / 12) * rr, math.sin(i * math.tau / 12) * rr) for i in range(12)])
    hub_obj = add_loft(f"{name}_Hub", hub_rings, rim_mat, cap_start=True, cap_end=True, smooth=True, tile=0.5)
    hub_obj.location = center
    hub_obj.rotation_euler = Euler(cant, "XYZ")
    return [tire, rim_obj, hub_obj]


def apply_group_transform(objs, loc=(0, 0, 0), rot=(0, 0, 0), pivot=(0, 0, 0)):
    """Rotate & translate a list of objects rigidly around a pivot point."""
    bpy.context.view_layer.update()
    piv = Vector(pivot)
    rot_m = Euler(rot, "XYZ").to_matrix().to_4x4()
    trans_m = Matrix.Translation(Vector(loc))
    xform = trans_m @ Matrix.Translation(piv) @ rot_m @ Matrix.Translation(-piv)
    for o in objs:
        o.matrix_world = xform @ o.matrix_world
    bpy.context.view_layer.update()


def ground_and_center_parts(center_xy=True):
    """Evaluate all PARTS and shift them so min Z = 0.0 (exact ground contact) and centered XY."""
    bpy.context.view_layer.update()
    deps = bpy.context.evaluated_depsgraph_get()
    xs, ys, zs = [], [], []
    for o in PARTS:
        if o.type != "MESH" or not o.data or len(o.data.vertices) == 0:
            continue
        eo = o.evaluated_get(deps)
        me = bpy.data.meshes.new_from_object(eo, depsgraph=deps)
        mw = o.matrix_world
        for v in me.vertices:
            w = mw @ v.co
            xs.append(w.x)
            ys.append(w.y)
            zs.append(w.z)
        bpy.data.meshes.remove(me, do_unlink=True)
    min_x, max_x = min(xs), max(xs)
    min_y, max_y = min(ys), max(ys)
    min_z, max_z = min(zs), max(zs)
    dx = -(min_x + max_x) * 0.5 if center_xy else 0.0
    dy = -(min_y + max_y) * 0.5 if center_xy else 0.0
    dz = -min_z
    shift = Vector((dx, dy, dz))
    for o in PARTS:
        o.location = o.location + shift
    bpy.context.view_layer.update()
    return (max_x - min_x, max_y - min_y, max_z - min_z)


# =============================================================================
# 1. SM_Wreck_Hilux (~5.1m Y, 1.85m X, 1.65m Z)
# =============================================================================

def build_wreck_hilux(tex: dict[str, Path]):
    reset_scene()
    m_paint = make_pbr_mat("M_Hilux_Paint", (0.68, 0.64, 0.56), metal=0.18, rough=0.78, tex_path=tex["hilux_paint"])
    m_rust = make_pbr_mat("M_Hilux_Rust", (0.36, 0.19, 0.11), metal=0.42, rough=0.84, tex_path=tex["burnt_rust"])
    m_char = make_pbr_mat("M_Hilux_Char", (0.09, 0.09, 0.09), metal=0.15, rough=0.92, tex_path=tex["charred_rubber"])
    m_tire = make_pbr_mat("M_Hilux_Tire", (0.11, 0.11, 0.10), metal=0.0, rough=0.90, tex_path=tex["charred_rubber"])
    m_steel = make_pbr_mat("M_Hilux_Steel", (0.28, 0.27, 0.26), metal=0.72, rough=0.58, tex_path=tex["burnt_rust"])
    m_glass = make_pbr_mat("M_Hilux_GlassShard", (0.52, 0.58, 0.60), metal=0.10, rough=0.22)

    body_objs = []

    # 1) Ladder chassis rails & axles
    for sx in (-0.42, 0.42):
        body_objs.append(add_box(f"ChassisRail_{sx:+.0f}", (sx, 0.0, 0.40), (0.10, 4.70, 0.14), m_rust, bevel=0.01))
    # Crossmembers
    for cy in (-2.15, -1.35, -0.30, 0.85, 2.10):
        body_objs.append(add_box(f"Crossmember_{cy:+.1f}", (0.0, cy, 0.39), (0.94, 0.10, 0.10), m_rust, bevel=0.008))
    # Front & rear axles + differentials
    for ay in (1.50, -1.40):
        body_objs.append(add_cyl(f"Axle_{ay:+.1f}", (-0.78, ay, 0.34), (0.78, ay, 0.34), 0.055, m_char, sides=14))
        body_objs.append(add_box(f"Diff_{ay:+.1f}", (0.08, ay, 0.34), (0.24, 0.24, 0.22), m_char, bevel=0.04))
    # Exhaust pipe hanging slightly loose underneath
    body_objs.append(add_cyl("ExhaustPipe", (-0.28, 0.90, 0.31), (-0.36, -2.32, 0.24), 0.032, m_rust, sides=12))

    # 2) Front engine bay & fenders (Y = +1.08 .. +2.48)
    # Left & right front fenders with wheel-arch clearance over Y=+1.50
    for sx in (-1.0, 1.0):
        # Upper fender skirt above front wheel
        body_objs.append(add_box(f"FrontFenderTop_{sx:+.0f}", (sx * 0.84, 1.78, 0.91), (0.14, 1.40, 0.26), m_paint, bevel=0.02))
        # Forward cheek ahead of front wheel
        body_objs.append(add_box(f"FrontFenderFore_{sx:+.0f}", (sx * 0.84, 2.26, 0.64), (0.14, 0.44, 0.34), m_paint, bevel=0.02))
        # Aft cheek behind front wheel
        body_objs.append(add_box(f"FrontFenderAft_{sx:+.0f}", (sx * 0.84, 1.06, 0.64), (0.14, 0.28, 0.36), m_paint, bevel=0.02))
        # Smooth curved wheel-arch flare brow
        for ai in range(9):
            a = math.radians(12 + ai * 19.5)
            fy = 1.50 + math.cos(a) * 0.43
            fz = 0.37 + math.sin(a) * 0.44
            body_objs.append(
                add_box(f"FrontArch_{sx:+.0f}_{ai}", (sx * 0.90, fy, fz), (0.045, 0.16, 0.045), m_char,
                        rot=(a - math.pi * 0.5, 0.0, 0.0), bevel=0.008)
            )
    # Dark engine bay inner tub & visible burnt inline-4 engine block
    body_objs.append(add_box("EngineBayFloor", (0.0, 1.74, 0.52), (1.36, 1.24, 0.08), m_char, bevel=0.008))
    body_objs.append(add_box("Firewall", (0.0, 1.10, 0.78), (1.60, 0.08, 0.56), m_char, bevel=0.01))
    body_objs.append(add_box("EngineBlock", (0.0, 1.66, 0.72), (0.46, 0.68, 0.38), m_rust, bevel=0.025))
    body_objs.append(add_box("ValveCover", (0.0, 1.66, 0.94), (0.34, 0.58, 0.10), m_steel, bevel=0.018))
    body_objs.append(add_box("RadiatorCore", (0.0, 2.24, 0.76), (0.96, 0.10, 0.44), m_char, bevel=0.01))
    body_objs.append(add_cyl("AirCleaner", (0.38, 1.72, 0.86), (0.38, 1.72, 0.98), 0.14, m_rust, sides=16))

    # Front grille fascia, slatted bars, recessed headlight sockets & bent steel bumper
    body_objs.append(add_box("FrontGrilleBack", (0.0, 2.43, 0.78), (1.58, 0.06, 0.32), m_char, bevel=0.01))
    # Horizontal Hilux grille slats
    for gz in (0.70, 0.78, 0.86):
        body_objs.append(add_box(f"GrilleSlat_{gz:.2f}", (0.0, 2.47, gz), (0.96, 0.04, 0.032), m_steel, bevel=0.005))
    # Headlight bezels + recessed dark sockets (right headlight shattered)
    for sx in (-1.0, 1.0):
        body_objs.append(add_box(f"HeadlightBezel_{sx:+.0f}", (sx * 0.66, 2.46, 0.80), (0.28, 0.06, 0.22), m_steel, bevel=0.01))
        body_objs.append(add_box(f"HeadlightSocket_{sx:+.0f}", (sx * 0.66, 2.48, 0.80), (0.22, 0.04, 0.16), m_char, bevel=0.008))
    # Heavy front steel bumper (slightly crumpled & twisted)
    body_objs.append(
        add_box("FrontBumper", (0.02, 2.53, 0.52), (1.84, 0.18, 0.18), m_steel, rot=(0.0, 0.04, -0.05), bevel=0.018)
    )
    # Popped / buckled front hood (hinged up at front lip revealing engine bay!)
    hood_objs = [
        add_box("HoodMain", (0.0, 1.78, 1.07), (1.56, 1.30, 0.055), m_paint, bevel=0.02),
        add_box("HoodPowerBulge", (0.0, 1.74, 1.105), (0.88, 1.06, 0.028), m_paint, bevel=0.015),
    ]
    apply_group_transform(hood_objs, loc=(0.0, 0.0, 0.04), rot=(math.radians(11.5), math.radians(-2.2), 0.0), pivot=(0.0, 1.14, 1.06))
    body_objs.extend(hood_objs)

    # 3) Distinct Boxy Pickup Cabin (Y = -0.34 .. +1.10, Z = 0.44 .. 1.66)
    # Cab floor & sills
    body_objs.append(add_box("CabFloor", (0.0, 0.38, 0.49), (1.66, 1.46, 0.08), m_char, bevel=0.01))
    # Left & right lower doors (with scorched paint + dark inner lining)
    for sx in (-1.0, 1.0):
        body_objs.append(add_box(f"DoorLower_{sx:+.0f}", (sx * 0.83, 0.38, 0.77), (0.12, 1.42, 0.54), m_paint, bevel=0.02))
        # Door handle & side mirror bracket (driver mirror dangling)
        body_objs.append(add_box(f"DoorHandle_{sx:+.0f}", (sx * 0.90, 0.02, 0.92), (0.04, 0.14, 0.04), m_char, bevel=0.005))
        if sx < 0:
            body_objs.append(add_box("SideMirrorL", (-0.98, 0.86, 1.06), (0.14, 0.06, 0.18), m_char, rot=(0.15, 0.22, 0.10), bevel=0.01))
    # Cab rear bulkhead lower + upper window frame (distinct separation from cargo bed!)
    body_objs.append(add_box("CabBackLower", (0.0, -0.32, 0.79), (1.72, 0.10, 0.56), m_paint, bevel=0.02))
    body_objs.append(add_box("CabBackHeader", (0.0, -0.32, 1.56), (1.60, 0.10, 0.14), m_paint, bevel=0.02))
    # Sloped A-pillars, sturdy B-pillars, top door rails
    for sx in (-1.0, 1.0):
        body_objs.append(add_cyl(f"APillar_{sx:+.0f}", (sx * 0.78, 1.06, 1.03), (sx * 0.69, 0.66, 1.60), 0.048, m_paint, sides=8, smooth=False))
        body_objs.append(add_box(f"BPillar_{sx:+.0f}", (sx * 0.74, -0.30, 1.32), (0.10, 0.13, 0.58), m_paint, bevel=0.012))
        body_objs.append(add_box(f"RoofRail_{sx:+.0f}", (sx * 0.70, 0.18, 1.60), (0.10, 1.02, 0.09), m_paint, bevel=0.015))
    # Windshield top header & slightly heat-dented roof panel
    body_objs.append(add_box("WindshieldHeader", (0.0, 0.66, 1.60), (1.44, 0.12, 0.09), m_paint, bevel=0.015))
    body_objs.append(add_box("CabRoof", (0.0, 0.17, 1.64), (1.46, 1.04, 0.07), m_paint, rot=(0.02, -0.02, 0.0), bevel=0.025))

    # Blown-out glass corner shards in windshield & rear window
    body_objs.append(add_box("WindshieldShardL", (-0.58, 0.94, 1.18), (0.24, 0.02, 0.22), m_glass, rot=(math.radians(-35), 0.0, 0.08), bevel=0.002))
    body_objs.append(add_box("WindshieldShardR", (0.56, 0.76, 1.46), (0.22, 0.02, 0.18), m_glass, rot=(math.radians(-35), 0.0, -0.12), bevel=0.002))

    # Charred cab interior (dashboard, steering wheel, bench seats — unmistakably hollow!)
    body_objs.append(add_box("Dashboard", (0.0, 0.92, 0.92), (1.48, 0.34, 0.24), m_char, bevel=0.02))
    body_objs.append(add_cyl("SteeringColumn", (-0.38, 0.96, 0.88), (-0.38, 0.66, 1.02), 0.025, m_steel, sides=10))
    # Steering wheel ring
    for i in range(10):
        a0 = i * math.tau / 10
        a1 = (i + 1) * math.tau / 10
        r = 0.17
        p0 = (-0.38 + math.cos(a0) * r, 0.64 - math.sin(a0) * r * 0.35, 1.03 + math.sin(a0) * r * 0.92)
        p1 = (-0.38 + math.cos(a1) * r, 0.64 - math.sin(a1) * r * 0.35, 1.03 + math.sin(a1) * r * 0.92)
        body_objs.append(add_cyl(f"SteerRim_{i}", p0, p1, 0.016, m_char, sides=8))
    body_objs.append(add_box("BenchSeatBase", (0.0, 0.16, 0.64), (1.42, 0.56, 0.18), m_char, bevel=0.025))
    body_objs.append(add_box("BenchSeatBack", (0.0, -0.14, 0.96), (1.42, 0.16, 0.54), m_char, rot=(math.radians(-12), 0.0, 0.0), bevel=0.025))

    # 4) Separate Pickup Cargo Bed (Y = -2.48 .. -0.43 — clear 8cm pickup gap behind cab!)
    body_objs.append(add_box("BedFloor", (0.0, -1.45, 0.58), (1.66, 2.04, 0.08), m_rust, bevel=0.01))
    # Bed floor ribs
    for rx in (-0.54, -0.27, 0.0, 0.27, 0.54):
        body_objs.append(add_box(f"BedRib_{rx:+.2f}", (rx, -1.45, 0.63), (0.05, 1.94, 0.025), m_char, bevel=0.004))
    # Bed front bulkhead
    body_objs.append(add_box("BedFrontWall", (0.0, -0.44, 0.84), (1.74, 0.08, 0.52), m_paint, bevel=0.015))
    # Bed side walls (with wheel-arch clearance over Y=-1.40) + rolled top rails + inner wheel wells
    for sx in (-1.0, 1.0):
        # Upper full-length bedside wall
        body_objs.append(add_box(f"BedWallTop_{sx:+.0f}", (sx * 0.85, -1.45, 0.94), (0.14, 2.06, 0.32), m_paint, bevel=0.02))
        # Lower bedside fore/aft of rear wheel
        body_objs.append(add_box(f"BedWallFore_{sx:+.0f}", (sx * 0.85, -0.74, 0.68), (0.14, 0.64, 0.28), m_paint, bevel=0.02))
        body_objs.append(add_box(f"BedWallAft_{sx:+.0f}", (sx * 0.85, -2.14, 0.68), (0.14, 0.66, 0.28), m_paint, bevel=0.02))
        # Rolled steel top rail lip
        body_objs.append(add_box(f"BedRailLip_{sx:+.0f}", (sx * 0.84, -1.45, 1.11), (0.17, 2.08, 0.045), m_rust, bevel=0.01))
        # Inner cargo wheel-well box hump
        body_objs.append(add_box(f"BedWheelWell_{sx:+.0f}", (sx * 0.64, -1.40, 0.72), (0.30, 0.86, 0.24), m_rust, bevel=0.02))
        # Smooth curved rear wheel arch flare
        for ai in range(9):
            a = math.radians(12 + ai * 19.5)
            fy = -1.40 + math.cos(a) * 0.43
            fz = 0.37 + math.sin(a) * 0.44
            body_objs.append(
                add_box(f"RearArch_{sx:+.0f}_{ai}", (sx * 0.91, fy, fz), (0.045, 0.16, 0.045), m_char,
                        rot=(a - math.pi * 0.5, 0.0, 0.0), bevel=0.008)
            )
        # Vertical Hilux tail-light housing
        body_objs.append(add_box(f"TailLight_{sx:+.0f}", (sx * 0.82, -2.49, 0.88), (0.12, 0.06, 0.28), m_char, bevel=0.008))

    # Skewed / ajar tailgate hanging partially open & twisted at the rear!
    tailgate = add_box("TailgateAjar", (0.04, -2.58, 0.68), (1.58, 0.08, 0.48), m_paint,
                       rot=(math.radians(-58.0), math.radians(6.5), math.radians(-5.0)), bevel=0.015)
    body_objs.append(tailgate)
    # Rear step bumper
    body_objs.append(add_box("RearBumper", (0.0, -2.54, 0.50), (1.82, 0.16, 0.14), m_steel, bevel=0.015))

    # 5) Twisted Steel Technical Pedestal Gun-Mount Post in center of bed!
    gun_base = (0.0, -1.32, 0.64)
    body_objs.append(add_box("GunMountBasePlate", gun_base, (0.42, 0.42, 0.04), m_steel, bevel=0.008))
    # Pedestal post (bent/twisted ~12 deg to right-rear!)
    post_mid = (0.02, -1.32, 1.18)
    post_top = (0.14, -1.42, 1.66)
    body_objs.append(add_cyl("GunMountPostLow", gun_base, post_mid, 0.052, m_steel, sides=16))
    body_objs.append(add_cyl("GunMountPostBent", post_mid, post_top, 0.048, m_rust, sides=16))
    # 3 welded tripod brace struts anchored to the bed floor & rails
    for bx, by, bz in [(-0.56, -0.82, 0.66), (0.56, -0.82, 0.66), (0.0, -1.96, 0.66)]:
        body_objs.append(add_cyl(f"GunBrace_{bx:+.1f}_{by:+.1f}", (bx, by, bz), (0.02, -1.32, 1.15), 0.024, m_steel, sides=10))
    # Shattered U-cradle pintle yoke & ammo-box bracket at top of pedestal
    body_objs.append(add_box("GunYokeBase", post_top, (0.28, 0.10, 0.05), m_steel, rot=(0.12, 0.20, 0.35), bevel=0.008))
    body_objs.append(add_box("GunYokeArmL", (post_top[0] - 0.11, post_top[1] + 0.04, post_top[2] + 0.09), (0.04, 0.08, 0.18), m_steel, rot=(0.12, 0.20, 0.35), bevel=0.006))
    body_objs.append(add_box("GunYokeArmR", (post_top[0] + 0.12, post_top[1] - 0.03, post_top[2] + 0.07), (0.04, 0.08, 0.15), m_rust, rot=(0.18, 0.32, 0.35), bevel=0.006))
    body_objs.append(add_box("AmmoTrayBracket", (post_top[0] - 0.18, post_top[1] - 0.08, post_top[2] - 0.06), (0.22, 0.14, 0.16), m_rust, rot=(0.10, 0.22, 0.35), bevel=0.01))
    # Cab roll-bar / headache rack behind cab (classic technical silhouette!)
    for sx in (-0.78, 0.78):
        body_objs.append(add_cyl(f"HeadachePost_{sx:+.1f}", (sx, -0.45, 1.10), (sx * 0.88, -0.42, 1.62), 0.028, m_steel, sides=12))
    body_objs.append(add_cyl("HeadacheTopBar", (-0.69, -0.42, 1.62), (0.69, -0.42, 1.62), 0.028, m_steel, sides=12))

    # Tilt entire upper body slightly nose-down & canted on blown front-right suspension!
    apply_group_transform(
        body_objs,
        loc=(0.0, 0.0, -0.04),
        rot=(math.radians(-3.2), math.radians(2.6), 0.0),
        pivot=(0.0, -0.40, 0.45),
    )

    # 6) 4 Deflated / Charred Wheels & Stamped Steel Rims
    add_wheel("Wheel_FL", (-0.79, 1.50, 0.37), 0.37, 0.26, m_tire, m_steel, deflate=0.14)
    add_wheel("Wheel_FR", (0.79, 1.50, 0.33), 0.36, 0.26, m_tire, m_rust, deflate=0.26, cant=(0.0, math.radians(9.0), math.radians(-11.0)))
    add_wheel("Wheel_RL", (-0.79, -1.40, 0.38), 0.38, 0.26, m_tire, m_steel, deflate=0.10)
    add_wheel("Wheel_RR", (0.79, -1.40, 0.36), 0.38, 0.26, m_tire, m_steel, deflate=0.16)

    dims = ground_and_center_parts(center_xy=True)
    return dims


# =============================================================================
# 2. SM_Wreck_T72 (~6.6m hull Y, 3.45m X, 2.15m Z)
# =============================================================================

def build_wreck_t72(tex: dict[str, Path]):
    reset_scene()
    m_olive = make_pbr_mat("M_T72_Olive", (0.28, 0.31, 0.20), metal=0.30, rough=0.76, tex_path=tex["soviet_olive"])
    m_rust = make_pbr_mat("M_T72_Rust", (0.34, 0.17, 0.09), metal=0.48, rough=0.84, tex_path=tex["burnt_rust"])
    m_dark = make_pbr_mat("M_T72_DarkSteel", (0.13, 0.13, 0.12), metal=0.55, rough=0.72, tex_path=tex["charred_rubber"])
    m_rubber = make_pbr_mat("M_T72_Rubber", (0.11, 0.11, 0.10), metal=0.05, rough=0.90, tex_path=tex["charred_rubber"])

    # 1) Low Wide Hull with Sharply-Sloped Front Glacis Plate
    # Side profile (Y, Z) extruded across central hull width X = -1.16 .. +1.16
    hull_yz = [
        (3.26, 0.72),   # Sharp bow tip
        (1.66, 1.24),   # Upper glacis top (~68 deg Soviet slope!)
        (-1.10, 1.24),  # Fighting compartment roof
        (-1.18, 1.28),  # Engine deck step
        (-3.16, 1.24),  # Rear engine deck
        (-3.26, 0.76),  # Upper rear plate
        (-2.98, 0.44),  # Lower rear belly
        (2.68, 0.44),   # Lower belly
    ]
    add_extruded_poly_x("T72_MainHull", hull_yz, -1.14, 1.14, m_olive, bevel=0.025, tile=1.8)

    # Sponson fender shelves over tracks (X = ±1.14 .. ±1.68)
    for sx in (-1.0, 1.0):
        sponson_yz = [
            (3.16, 0.90),
            (2.86, 1.06),
            (-3.12, 1.08),
            (-3.18, 0.94),
            (2.94, 0.84),
        ]
        add_extruded_poly_x(f"T72_Fender_{sx:+.0f}", sponson_yz, sx * 1.12, sx * 1.66, m_olive, bevel=0.015, tile=1.6)
        # Fender stowage boxes / fuel cells along track shelves
        for by, blen in [(0.75, 1.15), (-0.75, 1.25), (-2.15, 0.95)]:
            add_box(f"T72_SponsonBox_{sx:+.0f}_{by:+.1f}", (sx * 1.44, by, 1.18), (0.38, blen, 0.22), m_olive, bevel=0.015)

    # Front Glacis V-shaped splash guard rib, tow shackles, driver periscope, front mudguards
    add_box("GlacisSplashL", (-0.52, 2.52, 0.98), (1.06, 0.08, 0.10), m_olive, rot=(0.0, 0.0, math.radians(-16)), bevel=0.01)
    add_box("GlacisSplashR", (0.52, 2.52, 0.98), (1.06, 0.08, 0.10), m_olive, rot=(0.0, 0.0, math.radians(16)), bevel=0.01)
    add_box("DriverPeriscopeHood", (0.0, 1.72, 1.29), (0.44, 0.34, 0.12), m_dark, bevel=0.015)
    for sx in (-0.74, 0.74):
        add_box(f"TowHook_{sx:+.0f}", (sx, 3.24, 0.72), (0.14, 0.20, 0.12), m_rust, bevel=0.015)
    # Front mudguards (right one bent upward from blast!)
    add_box("FrontMudguardL", (-1.42, 3.24, 0.82), (0.56, 0.34, 0.06), m_olive, rot=(math.radians(-24), 0.0, 0.0), bevel=0.01)
    add_box("FrontMudguardR", (1.42, 3.18, 0.96), (0.56, 0.34, 0.06), m_rust, rot=(math.radians(32), math.radians(12), 0.0), bevel=0.01)

    # Rear engine deck dark cooling louvers & twin cylindrical external fuel drums!
    for ly in (-1.52, -2.02, -2.52):
        add_box(f"EngineLouver_{ly:.2f}", (0.0, ly, 1.29), (1.68, 0.38, 0.05), m_dark, bevel=0.008)
        for slat in range(-3, 4):
            add_box(f"LouverSlat_{ly:.2f}_{slat}", (0.0, ly + slat * 0.048, 1.32), (1.60, 0.02, 0.03), m_rust, bevel=0.003)
    # Twin rear external cylindrical fuel drums (right drum visibly dented & skewed!)
    add_cyl("RearFuelDrumL", (-0.98, -3.34, 1.04), (-0.12, -3.34, 1.04), 0.22, m_olive, sides=18)
    add_cyl("RearFuelDrumR", (0.14, -3.36, 1.02), (0.98, -3.26, 0.90), 0.21, m_rust, sides=18)
    # Unditching log strapped at rear
    add_cyl("UnditchingLog", (-1.12, -3.24, 0.66), (1.12, -3.24, 0.66), 0.10, m_dark, sides=12)

    # 2) Running Gear: 6 Large Distinct T-72 Road Wheels per side + Sprocket + Idler + Tracks!
    wheel_ys = [2.25, 1.35, 0.45, -0.45, -1.35, -2.25]
    for sx in (-1.0, 1.0):
        wx = sx * 1.38
        for i, wy in enumerate(wheel_ys):
            add_wheel(f"T72_RoadWheel_{sx:+.0f}_{i}", (wx, wy, 0.41), 0.375, 0.46, m_rubber, m_olive if sx < 0 else m_rust, sides=18)
        # Rear toothed drive sprocket & front idler
        add_wheel(f"T72_Sprocket_{sx:+.0f}", (wx, -2.90, 0.66), 0.31, 0.44, m_dark, m_rust, sides=16)
        add_wheel(f"T72_Idler_{sx:+.0f}", (wx, 2.88, 0.68), 0.29, 0.44, m_dark, m_olive, sides=16)

        # Left side intact track belt
        if sx < 0:
            # Bottom ground run
            add_box("TrackL_Bot", (wx, 0.0, 0.035), (0.56, 4.95, 0.07), m_dark, bevel=0.008)
            # Top return run
            add_box("TrackL_Top", (wx, 0.0, 0.86), (0.56, 5.75, 0.07), m_dark, bevel=0.008)
            # Front & rear angled track ramps
            add_box("TrackL_FrontSlope", (wx, 2.70, 0.36), (0.56, 0.88, 0.07), m_dark, rot=(math.radians(44), 0.0, 0.0), bevel=0.008)
            add_box("TrackL_RearSlope", (wx, -2.70, 0.36), (0.56, 0.88, 0.07), m_dark, rot=(math.radians(-44), 0.0, 0.0), bevel=0.008)
        else:
            # Right track BROKEN & SPILLED FORWARD cleanly ahead of the front idler!
            add_box("TrackR_Bot", (wx, -0.15, 0.035), (0.56, 4.70, 0.07), m_dark, bevel=0.008)
            add_box("TrackR_RearSlope", (wx, -2.70, 0.36), (0.56, 0.88, 0.07), m_dark, rot=(math.radians(-44), 0.0, 0.0), bevel=0.008)
            add_box("TrackR_TopBack", (wx, -0.35, 0.86), (0.56, 4.95, 0.07), m_dark, bevel=0.008)
            # Snapped forward track length draped down cleanly in front of front idler onto ground!
            add_box("TrackR_SnappedDrop", (wx + 0.04, 2.75, 0.46), (0.56, 1.12, 0.07), m_dark, rot=(math.radians(-42), 0.04, 0.05), bevel=0.008)
            add_box("TrackR_SpilledFlat", (wx + 0.14, 3.68, 0.045), (0.56, 1.25, 0.07), m_dark, rot=(0.0, 0.0, math.radians(-10)), bevel=0.008)
            # Articulated transverse track grouser ribs on spilled forward track!
            for gi in range(9):
                gy = 3.12 + gi * 0.135
                gx = wx + 0.08 + gi * 0.018
                add_box(f"TrackR_Grouser_{gi}", (gx, gy, 0.095), (0.58, 0.05, 0.035), m_rust, rot=(0.0, 0.0, math.radians(-10)), bevel=0.004)

        # Side rubber-steel skirt fragments (partially torn/missing on right side!)
        skirt_ys = [2.25, 1.25, 0.25, -0.75, -1.75, -2.65]
        for si, sy in enumerate(skirt_ys):
            if sx > 0 and si in (0, 1, 3):
                continue  # blown off on damaged side!
            bend = math.radians(14.0) if (sx > 0 and si == 2) else 0.0
            add_box(
                f"SideSkirt_{sx:+.0f}_{si}",
                (sx * 1.70, sy, 0.76),
                (0.05, 0.92, 0.48),
                m_rubber if si % 2 == 0 else m_olive,
                rot=(0.0, bend, 0.0),
                bevel=0.008,
            )

    # Charred black turret ring cavity underneath canted turret
    add_cyl("TurretRingCavity", (0.0, 0.25, 1.20), (0.0, 0.25, 1.34), 1.04, m_dark, sides=24)

    # 3) Iconic Low Rounded "Frying-Pan" Cast Turret (Canted / Blown Off-Center!)
    turret_objs = []
    # Loft 6 smooth elliptical/cheek-bulged dome rings for unmistakable T-72 frying-pan profile
    turret_levels = [
        (0.00, 1.22, 1.32, 0.08),
        (0.14, 1.26, 1.36, 0.10),
        (0.32, 1.18, 1.28, 0.08),
        (0.50, 0.98, 1.06, 0.04),
        (0.62, 0.72, 0.78, 0.00),
        (0.68, 0.44, 0.48, 0.00),
    ]
    n_seg = 28
    t_rings = []
    for lz, rx, ry, cheek in turret_levels:
        ring = []
        for i in range(n_seg):
            a = i * math.tau / n_seg
            ca, sa = math.cos(a), math.sin(a)
            # Slightly fuller front armor cheeks (+Y) and flatter bustle rear (-Y)
            ry_eff = ry * (1.06 if sa > 0 else 0.92)
            rx_eff = rx * (1.0 + cheek * max(0.0, sa))
            ring.append((ca * rx_eff, sa * ry_eff, lz))
        t_rings.append(ring)
    turret_objs.append(add_loft("T72_CastTurretDome", t_rings, m_olive, cap_start=True, cap_end=True, smooth=True, tile=1.5))

    # Gun mantlet recess collar & canvas shroud at turret front (+Y)
    turret_objs.append(add_box("T72_Mantlet", (0.0, 1.32, 0.34), (0.64, 0.30, 0.34), m_dark, bevel=0.03))
    # IR Luna searchlight on right cheek (slightly skewed)
    turret_objs.append(add_cyl("LunaSearchlight", (0.58, 1.24, 0.44), (0.58, 1.44, 0.40), 0.14, m_dark, sides=16))

    # Tucha 81mm smoke-grenade discharger tubes (4 angled tubes per cheek!)
    for sx in (-1.0, 1.0):
        turret_objs.append(add_box(f"SmokeRack_{sx:+.0f}", (sx * 0.98, 0.88, 0.42), (0.28, 0.20, 0.12), m_dark, bevel=0.01))
        for ti in range(4):
            off = -0.10 + ti * 0.068
            p0 = (sx * (0.94 + off * 0.3), 0.86 + off * 0.4, 0.46)
            p1 = (sx * (1.04 + off * 0.5), 1.12 + off * 0.4, 0.62)
            turret_objs.append(add_cyl(f"SmokeTube_{sx:+.0f}_{ti}", p0, p1, 0.036, m_dark, sides=10))

    # Blown-open commander cupola hatch (right-rear roof) & gunner hatch (left roof)
    turret_objs.append(add_cyl("CommanderCupola", (0.44, -0.18, 0.64), (0.44, -0.18, 0.82), 0.32, m_olive, sides=18))
    turret_objs.append(add_cyl("CupolaHole", (0.44, -0.18, 0.66), (0.44, -0.18, 0.83), 0.25, m_dark, sides=16))
    # Open commander hatch lid swung wide back!
    turret_objs.append(
        add_box("CommanderHatchOpen", (0.44, -0.52, 1.02), (0.52, 0.07, 0.52), m_rust, rot=(math.radians(-22), 0.0, 0.0), bevel=0.02)
    )
    # Gunner hatch (ajar)
    turret_objs.append(add_cyl("GunnerCupola", (-0.42, -0.12, 0.64), (-0.42, -0.12, 0.74), 0.28, m_olive, sides=16))
    turret_objs.append(
        add_box("GunnerHatchAjar", (-0.52, -0.12, 0.84), (0.48, 0.48, 0.06), m_olive, rot=(0.0, math.radians(-28), 0.0), bevel=0.02)
    )
    # Rear turret stowage bustle boxes & snorkel tube
    turret_objs.append(add_box("TurretBustleBox", (0.0, -1.24, 0.40), (1.32, 0.32, 0.32), m_olive, bevel=0.015))
    turret_objs.append(add_cyl("SnorkelTube", (-0.84, -1.36, 0.56), (0.84, -1.36, 0.56), 0.085, m_rust, sides=12))

    # Long 125mm 2A46 Smoothbore Gun Barrel drooped at -14 deg with mid-barrel bore evacuator!
    gun_objs = []
    # Main barrel root -> bore evacuator -> muzzle (total 4.35 m beyond mantlet!)
    gun_objs.append(add_cyl("GunBarrel_Root", (0.0, 0.0, 0.0), (0.0, 1.85, 0.0), 0.112, m_olive, r2=0.095, sides=20))
    gun_objs.append(add_cyl("GunBoreEvacuator", (0.0, 1.80, 0.0), (0.0, 2.58, 0.0), 0.152, m_olive, r2=0.148, sides=22))
    gun_objs.append(add_cyl("GunBarrel_Fore", (0.0, 2.55, 0.0), (0.0, 4.35, 0.0), 0.088, m_rust, r2=0.076, sides=20))
    gun_objs.append(add_cyl("GunMuzzleRing", (0.0, 4.24, 0.0), (0.0, 4.38, 0.0), 0.086, m_dark, sides=18))
    # Droop gun barrel -14 degrees downward from mantlet!
    apply_group_transform(gun_objs, loc=(0.0, 1.38, 0.34), rot=(math.radians(-14.0), 0.0, 0.0), pivot=(0.0, 0.0, 0.0))
    turret_objs.extend(gun_objs)

    # Cant & blow entire T-72 turret slightly off-center (18 deg yaw, 6 deg tilt!)
    apply_group_transform(
        turret_objs,
        loc=(0.15, 0.28, 1.28),
        rot=(math.radians(-4.5), math.radians(5.2), math.radians(18.0)),
        pivot=(0.0, 0.0, 0.0),
    )

    dims = ground_and_center_parts(center_xy=True)
    return dims


# =============================================================================
# 3. SM_Wreck_BMP2 (~6.7m hull Y, 3.15m X, 2.15m Z)
# =============================================================================

def build_wreck_bmp2(tex: dict[str, Path]):
    reset_scene()
    m_olive = make_pbr_mat("M_BMP2_Olive", (0.30, 0.33, 0.21), metal=0.28, rough=0.76, tex_path=tex["soviet_olive"])
    m_rust = make_pbr_mat("M_BMP2_Rust", (0.35, 0.18, 0.09), metal=0.45, rough=0.84, tex_path=tex["burnt_rust"])
    m_dark = make_pbr_mat("M_BMP2_DarkSteel", (0.12, 0.12, 0.11), metal=0.52, rough=0.76, tex_path=tex["charred_rubber"])
    m_rubber = make_pbr_mat("M_BMP2_Rubber", (0.11, 0.11, 0.10), metal=0.05, rough=0.90, tex_path=tex["charred_rubber"])

    # 1) Iconic Sharp Wedge-Prowed Amphibious Boat-Nose Hull!
    # Forward & mid hull profile (Y = -1.60 .. +3.35)
    fore_yz = [
        (3.35, 0.88),   # Iconic knife-edge amphibious boat prow!
        (1.05, 1.38),   # Long sharp sloped upper glacis
        (-1.60, 1.38),  # Fighting deck roof
        (-1.60, 0.44),  # Flat belly
        (2.45, 0.44),   # Forward belly
    ]
    add_extruded_poly_x("BMP2_ForeHull", fore_yz, -1.08, 1.08, m_olive, bevel=0.02, tile=1.8)

    # Hollowed rear troop compartment shell (Y = -3.30 .. -1.58) so open rear doors reveal dark interior!
    add_box("BMP2_TroopFloor", (0.0, -2.44, 0.48), (2.22, 1.74, 0.10), m_dark, bevel=0.01)
    add_box("BMP2_TroopRoof", (0.0, -2.44, 1.34), (2.16, 1.72, 0.08), m_olive, bevel=0.015)
    add_box("BMP2_TroopBulkhead", (0.0, -1.62, 0.90), (2.06, 0.08, 0.86), m_dark, bevel=0.01)
    for sx in (-1.0, 1.0):
        add_box(f"BMP2_TroopSide_{sx:+.0f}", (sx * 1.12, -2.44, 0.92), (0.16, 1.74, 0.84), m_olive, bevel=0.015)
        # Internal bench benches inside scorched troop bay
        add_box(f"BMP2_TroopBench_{sx:+.0f}", (sx * 0.30, -2.35, 0.72), (0.34, 1.35, 0.14), m_rust, bevel=0.01)

    # Angled Faceted Upper Side Sponsons (classic BMP sloped boat sides!)
    for sx in (-1.0, 1.0):
        spon_rings = [
            [(sx * 1.06, 3.22, 0.88), (sx * 1.50, 3.06, 0.88), (sx * 1.48, 3.04, 0.94), (sx * 1.06, 3.16, 0.94)],
            [(sx * 1.06, 1.05, 0.86), (sx * 1.52, 1.05, 0.88), (sx * 1.36, 1.05, 1.34), (sx * 1.06, 1.05, 1.38)],
            [(sx * 1.06, -3.28, 0.86), (sx * 1.52, -3.28, 0.88), (sx * 1.34, -3.28, 1.34), (sx * 1.06, -3.28, 1.38)],
        ]
        add_loft(f"BMP2_Sponson_{sx:+.0f}", spon_rings, m_olive, cap_start=True, cap_end=True, smooth=False, tile=1.6)
        # Firing port bulges along rear side sponsons
        for fy in (-1.65, -2.25, -2.85):
            add_box(f"BMP2_FiringPort_{sx:+.0f}_{fy:.2f}", (sx * 1.44, fy, 1.12), (0.08, 0.18, 0.14), m_dark, bevel=0.01)

    # Ribbed front glacis engine plate + trim vane + driver/commander forward-left hatches!
    for rib_x in (-0.42, -0.22, -0.02, 0.18, 0.38, 0.58):
        add_box(f"GlacisRib_{rib_x:+.2f}", (rib_x + 0.16, 2.28, 1.13), (0.045, 1.55, 0.035), m_olive,
                rot=(math.radians(-12.2), 0.0, 0.0), bevel=0.005)
    add_box("GlacisLouver", (0.42, 2.10, 1.17), (0.76, 0.72, 0.04), m_dark, rot=(math.radians(-12.2), 0.0, 0.0), bevel=0.008)
    # Trim vane on nose
    add_box("TrimVane", (0.0, 3.22, 0.94), (1.88, 0.24, 0.04), m_rust, rot=(math.radians(-14.0), 0.0, 0.0), bevel=0.008)
    # Forward-left driver hatch (closed) & commander hatch (ajar)
    add_box("DriverHatch", (-0.56, 1.24, 1.40), (0.54, 0.52, 0.06), m_olive, bevel=0.015)
    add_box("DriverPeriscope", (-0.56, 1.54, 1.42), (0.38, 0.16, 0.10), m_dark, bevel=0.01)
    add_box("RearRoofHatchL", (-0.50, -2.30, 1.40), (0.56, 0.76, 0.05), m_olive, bevel=0.012)
    add_box("RearRoofHatchR", (0.50, -2.30, 1.40), (0.56, 0.76, 0.05), m_rust, rot=(0.0, math.radians(16), 0.0), bevel=0.012)

    # BOTH Rear Troop-Compartment Fuel-Tank Doors BLOWN OPEN / AJAR!
    # Left door swung wide open (~105 deg outward)
    door_l = add_box("BMP2_RearDoorL", (-0.54, -3.32, 0.92), (0.98, 0.14, 0.80), m_olive, bevel=0.02)
    apply_group_transform([door_l], rot=(0.0, 0.0, math.radians(-108.0)), pivot=(-1.04, -3.30, 0.92))
    # Right door hanging bent ajar (~64 deg outward)
    door_r = add_box("BMP2_RearDoorR", (0.54, -3.32, 0.92), (0.98, 0.14, 0.80), m_rust, bevel=0.02)
    apply_group_transform([door_r], rot=(math.radians(5.0), 0.0, math.radians(66.0)), pivot=(1.04, -3.30, 0.92))

    # 2) Running Gear: 6 Smaller BMP Road Wheels + Front Drive Sprocket + Hydro Skirts + Tracks
    bmp_wheel_ys = [2.16, 1.30, 0.44, -0.42, -1.28, -2.14]
    for sx in (-1.0, 1.0):
        wx = sx * 1.28
        for i, wy in enumerate(bmp_wheel_ys):
            add_wheel(f"BMP2_RoadWheel_{sx:+.0f}_{i}", (wx, wy, 0.31), 0.275, 0.32, m_rubber, m_olive, sides=16)
        # Front toothed drive sprocket & rear idler
        add_wheel(f"BMP2_FrontSprocket_{sx:+.0f}", (wx, 2.86, 0.62), 0.25, 0.32, m_dark, m_rust, sides=16)
        add_wheel(f"BMP2_RearIdler_{sx:+.0f}", (wx, -2.84, 0.60), 0.23, 0.32, m_dark, m_olive, sides=14)
        # Track runs
        add_box(f"BMP2_TrackBot_{sx:+.0f}", (wx, 0.0, 0.03), (0.36, 4.70, 0.06), m_dark, bevel=0.006)
        add_box(f"BMP2_TrackTop_{sx:+.0f}", (wx, 0.0, 0.80), (0.36, 5.70, 0.06), m_dark, bevel=0.006)
        add_box(f"BMP2_TrackFront_{sx:+.0f}", (wx, 2.58, 0.33), (0.36, 0.88, 0.06), m_dark, rot=(math.radians(40), 0.0, 0.0), bevel=0.006)
        add_box(f"BMP2_TrackRear_{sx:+.0f}", (wx, -2.56, 0.32), (0.36, 0.86, 0.06), m_dark, rot=(math.radians(-40), 0.0, 0.0), bevel=0.006)
        # Amphibious side hydro-skirt panels (one damaged/missing on left)
        for si, sy in enumerate([2.10, 0.70, -0.70, -2.10]):
            if sx < 0 and si == 1:
                continue
            add_box(
                f"BMP2_HydroSkirt_{sx:+.0f}_{si}",
                (sx * 1.52, sy, 0.72),
                (0.05, 1.32, 0.32),
                m_olive if si != 2 else m_rust,
                rot=(0.0, math.radians(-10 * sx) if (sx < 0 and si == 2) else 0.0, 0.0),
                bevel=0.008,
            )

    # 3) Distinct Low Flat-Sloped Two-Man Hexagonal BMP-2 Turret (offset slightly rear-of-center!)
    turret_objs = []
    # Base wide flat hexagon -> tapered flat roof hexagon
    def hex_ring(z, rx, ry_f, ry_r):
        return [
            (rx * 0.46, ry_f, z),
            (rx, ry_f * 0.22, z),
            (rx * 0.90, -ry_r * 0.58, z),
            (rx * 0.48, -ry_r, z),
            (-rx * 0.48, -ry_r, z),
            (-rx * 0.90, -ry_r * 0.58, z),
            (-rx, ry_f * 0.22, z),
            (-rx * 0.46, ry_f, z),
        ]

    t_rings = [
        hex_ring(0.00, 0.98, 1.08, 1.06),
        hex_ring(0.28, 0.88, 0.96, 0.96),
        hex_ring(0.56, 0.68, 0.74, 0.78),
    ]
    turret_objs.append(add_loft("BMP2_HexTurret", t_rings, m_olive, cap_start=True, cap_end=True, smooth=False, tile=1.5))

    # Gun mantlet & armored recoil shroud
    turret_objs.append(add_box("BMP2_Mantlet", (0.0, 0.96, 0.28), (0.46, 0.34, 0.28), m_dark, bevel=0.02))

    # Long Thin 30mm 2A42 Autocannon Barrel + Double-Baffle Slotted Muzzle Brake!
    turret_objs.append(add_cyl("BMP2_30mmShroud", (0.0, 1.05, 0.30), (0.0, 1.62, 0.28), 0.068, m_dark, r2=0.056, sides=16))
    turret_objs.append(add_cyl("BMP2_30mmBarrel", (0.0, 1.58, 0.28), (0.0, 3.48, 0.20), 0.044, m_rust, r2=0.032, sides=16))
    # Distinct double-baffle muzzle brake
    turret_objs.append(add_box("BMP2_MuzzleBrake", (0.0, 3.52, 0.20), (0.11, 0.22, 0.09), m_dark, bevel=0.01))
    # Coaxial PKT port & gunner sight hood
    turret_objs.append(add_cyl("BMP2_CoaxPort", (-0.18, 1.02, 0.30), (-0.18, 1.38, 0.29), 0.024, m_dark, sides=10))
    turret_objs.append(add_box("BMP2_SightHood", (-0.36, 0.62, 0.62), (0.24, 0.32, 0.18), m_dark, bevel=0.015))
    # Twin 3-tube smoke dischargers on turret cheeks
    for sx in (-1.0, 1.0):
        for ti in range(3):
            p0 = (sx * 0.86, 0.16 + ti * 0.14, 0.36)
            p1 = (sx * 1.04, 0.36 + ti * 0.14, 0.50)
            turret_objs.append(add_cyl(f"BMP2_Smoke_{sx:+.0f}_{ti}", p0, p1, 0.034, m_dark, sides=10))

    # Roof-mounted AT-5 Konkurs ATGM launcher pintle & tapered launch tube!
    turret_objs.append(add_cyl("AT5_Pintle", (0.12, -0.05, 0.54), (0.12, -0.05, 0.78), 0.045, m_dark, sides=12))
    turret_objs.append(add_cyl("AT5_LaunchTube", (0.12, -0.58, 0.82), (0.14, 0.56, 0.76), 0.088, m_rust, r2=0.072, sides=16))
    # Twin roof hatches (commander hatch blown ajar)
    turret_objs.append(add_box("BMP2_TurretHatchL", (-0.34, -0.36, 0.58), (0.42, 0.44, 0.05), m_olive, bevel=0.012))
    turret_objs.append(add_box("BMP2_TurretHatchR", (0.36, -0.46, 0.74), (0.42, 0.06, 0.44), m_rust, rot=(math.radians(-24), 0.0, 0.0), bevel=0.012))

    # Position turret slightly rear-of-center, slightly slewed & battle-damaged!
    apply_group_transform(
        turret_objs,
        loc=(0.0, -0.34, 1.38),
        rot=(math.radians(1.8), math.radians(-2.4), math.radians(-14.0)),
        pivot=(0.0, 0.0, 0.0),
    )

    dims = ground_and_center_parts(center_xy=True)
    return dims


# =============================================================================
# 4. SM_CamoNet (~5.6m Y, 3.4m X, 2.05m Z)
# =============================================================================

def build_camo_net(tex: dict[str, Path]):
    reset_scene()
    # Dedicated material slot M_CamoNet_Scrim (remapped to /Game/Riverfront/CoverProps/M_CamoNet in UE!)
    m_scrim = make_pbr_mat(
        "M_CamoNet_Scrim",
        (0.32, 0.36, 0.22),
        metal=0.0,
        rough=0.88,
        tex_path=tex["camo_scrim"],
        alpha_clip=True,
        double_sided=True,
    )
    m_pole = make_pbr_mat("M_CamoNet_SteelPole", (0.24, 0.26, 0.23), metal=0.62, rough=0.52, tex_path=tex["soviet_olive"])
    m_stake = make_pbr_mat("M_CamoNet_Stake", (0.14, 0.14, 0.13), metal=0.50, rough=0.72, tex_path=tex["burnt_rust"])
    m_rope = make_pbr_mat("M_CamoNet_Rope", (0.34, 0.31, 0.23), metal=0.0, rough=0.92)

    hx = 1.42   # corner pole X
    hy = 2.46   # corner pole Y
    corner_z = 1.98
    center_z = 2.34

    # 1) 4 Corner telescopic steel spreader poles + dome spreader caps + ground stakes + guy-ropes
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            px, py = sx * hx, sy * hy
            # Lower wider telescopic section + upper inner tube + collar ring + foot pad
            add_cyl(f"PoleLow_{sx:+.0f}_{sy:+.0f}", (px, py, 0.0), (px, py, 1.10), 0.032, m_pole, sides=12)
            add_cyl(f"PoleHigh_{sx:+.0f}_{sy:+.0f}", (px, py, 1.08), (px, py, corner_z), 0.024, m_pole, sides=12)
            add_cyl(f"PoleCollar_{sx:+.0f}_{sy:+.0f}", (px, py, 1.04), (px, py, 1.14), 0.042, m_stake, sides=12)
            add_cyl(f"PoleFoot_{sx:+.0f}_{sy:+.0f}", (px, py, 0.0), (px, py, 0.04), 0.065, m_stake, sides=12)
            # Rounded net spreader cap at top of pole
            add_cyl(f"PoleCap_{sx:+.0f}_{sy:+.0f}", (px, py, corner_z - 0.03), (px, py, corner_z + 0.05), 0.13, m_stake, r2=0.05, sides=14)
            # Angled dark ground stake & taut braided guy-rope
            stx, sty = sx * (hx + 0.44), sy * (hy + 0.42)
            add_cyl(f"Stake_{sx:+.0f}_{sy:+.0f}", (stx, sty, 0.0), (stx + sx * 0.08, sty + sy * 0.08, 0.28), 0.020, m_stake, sides=8)
            add_cyl(f"GuyRope_{sx:+.0f}_{sy:+.0f}", (px, py, corner_z - 0.05), (stx + sx * 0.04, sty + sy * 0.04, 0.16), 0.008, m_rope, sides=6)

    # 2) Taller Center Ridge Pole + wide dome spreader disc (Z = 2.34m)
    add_cyl("CenterPoleLow", (0.0, 0.0, 0.0), (0.0, 0.0, 1.25), 0.038, m_pole, sides=14)
    add_cyl("CenterPoleHigh", (0.0, 0.0, 1.22), (0.0, 0.0, center_z), 0.030, m_pole, sides=14)
    add_cyl("CenterPoleCollar", (0.0, 0.0, 1.18), (0.0, 0.0, 1.30), 0.048, m_stake, sides=14)
    add_cyl("CenterPoleFoot", (0.0, 0.0, 0.0), (0.0, 0.0, 0.045), 0.085, m_stake, sides=14)
    add_cyl("CenterSpreader", (0.0, 0.0, center_z - 0.04), (0.0, 0.0, center_z + 0.06), 0.24, m_stake, r2=0.10, sides=18)

    # 3) ONE Continuous Finely Subdivided Organically Sagging Catenary Draped Net Mesh!
    # Grid spans nx x ny across X and Y, including smooth overhanging scalloped side skirts!
    nx, ny = 22, 30
    half_x = 1.72   # total ~3.44 m wide
    half_y = 2.82   # total ~5.64 m long

    verts = []
    uvs_grid = []
    for iy in range(ny + 1):
        ty = iy / ny  # 0..1
        vy = (ty * 2.0 - 1.0) * half_y
        ny_norm = abs(vy) / hy  # 0 at center, 1 at corner pole Y, >1 in skirt

        for ix in range(nx + 1):
            tx = ix / nx  # 0..1
            vx = (tx * 2.0 - 1.0) * half_x
            px, py = vx, vy  # Never mutate outer-loop vy!
            nx_norm = abs(vx) / hx  # 0 at center, 1 at corner pole X, >1 in skirt

            # Radial distance to center spreader dome
            r_center = math.hypot(vx / (hx * 0.92), vy / (hy * 0.92))
            # Distance to nearest corner spreader pole
            d_corner = min(
                math.hypot(vx - sx * hx, vy - sy * hy)
                for sx in (-1.0, 1.0)
                for sy in (-1.0, 1.0)
            )

            # Smooth tent height field: peak at center_z (2.38), supported at corners (2.02),
            # with genuine gravity catenary hammock sag between center and corners & along edges!
            center_lift = math.exp(-(r_center ** 2) * 2.35) * (center_z + 0.05 - 1.78)
            corner_lift = math.exp(-(d_corner / 0.56) ** 2) * (corner_z + 0.04 - 1.72)

            # Edge catenary droop between adjacent corner poles (strongest at mid-span edges)
            edge_sag_x = math.sin(min(1.0, nx_norm) * math.pi) * 0.16 * (min(1.0, ny_norm) ** 1.4)
            edge_sag_y = math.sin(min(1.0, ny_norm) * math.pi) * 0.22 * (min(1.0, nx_norm) ** 1.4)
            mid_sag = math.sin(min(1.0, nx_norm) * math.pi) * math.sin(min(1.0, ny_norm) * math.pi) * 0.14

            z = 1.78 + center_lift + corner_lift - edge_sag_x - edge_sag_y - mid_sag

            # Soft organic wind-wrinkle undulation across fabric
            wrinkle = (
                0.032 * math.sin(vx * 3.8 + vy * 2.4)
                + 0.022 * math.cos(vx * 5.6 - vy * 4.1)
                + 0.015 * math.sin(vy * 7.2 + 0.7)
            )
            z += wrinkle * min(1.0, r_center * 1.6)

            # Overhanging organic scalloped perimeter side skirts reaching down to Z ~ 0.95..1.25 m!
            over_x = max(0.0, abs(vx) - hx) / max(half_x - hx, 1e-4)
            over_y = max(0.0, abs(vy) - hy) / max(half_y - hy, 1e-4)
            over = max(over_x, over_y)
            if over > 0.0:
                scallop = 0.14 * math.sin(vy * 3.1 + vx * 2.6) + 0.09 * math.cos(vx * 4.8 - vy * 2.2)
                corner_hold = 1.0 - 0.35 * math.exp(-(d_corner / 0.65) ** 2)
                skirt_drop = (over ** 1.45) * (0.86 + scallop) * corner_hold
                z -= skirt_drop
                # Slight inward/outward flutter at skirt hem (applied to local px, py!)
                flutter = 0.06 * math.sin(vy * 3.7 + vx * 3.1) * over
                if abs(vx) > 0.1:
                    px += math.copysign(flutter, vx)
                if abs(vy) > 0.1:
                    py += math.copysign(flutter, vy)

            z = max(0.88, z)
            verts.append((px, py, z))
            # Clean tiled planar UVs: U in [0..3], V in [0..4] (matches 3.4m x 5.6m aspect!)
            uvs_grid.append((tx * 3.0, ty * 4.0))

    faces = []
    stride = nx + 1
    for iy in range(ny):
        for ix in range(nx):
            i0 = iy * stride + ix
            i1 = i0 + 1
            i2 = i1 + stride
            i3 = i0 + stride
            faces.append((i0, i1, i2, i3))

    net_obj = add_mesh("CamoNet_Canopy", verts, faces, m_scrim, smooth=True, auto_uv_tile=None, fix_normals=True)
    # Assign exact clean tiled planar UVs (0..4 x 0..3)
    me = net_obj.data
    uv_layer = me.uv_layers.new(name="UVMap").data
    for poly in me.polygons:
        for li in poly.loop_indices:
            vi = me.loops[li].vertex_index
            # Map Y length to U (0..4), X width to V (0..3)
            uv_x, uv_y = uvs_grid[vi]
            uv_layer[li].uv = (uv_y, uv_x)

    dims = ground_and_center_parts(center_xy=True)
    return dims


# =============================================================================
# 5. SM_DenseBrush (~5.8m Y, 2.2m X, 1.45m Z)
# =============================================================================

# Verified opaque botanical leaf UV ellipses strictly inside tree_small_02_leaves_diff_1k.jpg
# (zero black-background sampling when remapped to tree_small_02_leaves in UE5!)
VERIFIED_LEAF_UV_ISLANDS = [
    (0.14, 0.63, 0.052, 0.028),
    (0.13, 0.49, 0.048, 0.026),
    (0.32, 0.54, 0.060, 0.028),
    (0.33, 0.42, 0.055, 0.028),
    (0.75, 0.76, 0.042, 0.028),
    (0.62, 0.66, 0.046, 0.024),
    (0.77, 0.60, 0.046, 0.026),
]


def build_dense_brush(tex: dict[str, Path]):
    reset_scene()
    rng = random.Random(4207)

    tree_leaf_tex = TREE_TEX_DIR / "tree_small_02_leaves_diff_1k.jpg"
    tree_bark_tex = TREE_TEX_DIR / "tree_small_02_diff_1k.jpg"

    # Exact required slot names so import_riverfront_cover_props.py remaps to SM_RiverfrontTree materials!
    m_bark = make_pbr_mat(
        "M_BrushBark",
        (0.24, 0.19, 0.14),
        metal=0.0,
        rough=0.90,
        tex_path=tree_bark_tex if tree_bark_tex.is_file() else tex["furrow_soil"],
    )
    m_leaves = make_pbr_mat(
        "M_BrushLeaves",
        (0.24, 0.34, 0.18),
        metal=0.0,
        rough=0.68,
        tex_path=tree_leaf_tex if tree_leaf_tex.is_file() else tex["corn_leaf"],
        double_sided=True,
    )

    # 1) Build gnarled multi-branch woody stems & diverging twigs (10 irregular hedgerow root bases)
    bark_verts = []
    bark_faces = []
    bark_uvs = []
    twig_anchors = []  # (pos: Vector, dir: Vector, scale: float)

    def add_tapered_branch(pts, r_start, r_end, sides=6):
        ring_indices = []
        n_pts = len(pts)
        for pi, pt in enumerate(pts):
            t = pi / max(n_pts - 1, 1)
            r = r_start * (1.0 - t) + r_end * t
            if pi < n_pts - 1:
                tangent = (pts[pi + 1] - pt).normalized()
            else:
                tangent = (pt - pts[pi - 1]).normalized()
            up_ref = Vector((1.0, 0.0, 0.0)) if abs(tangent.z) > 0.9 else Vector((0.0, 0.0, 1.0))
            side_u = tangent.cross(up_ref).normalized()
            side_v = tangent.cross(side_u).normalized()
            ring = []
            for s in range(sides):
                a = s * math.tau / sides
                p = pt + (side_u * math.cos(a) + side_v * math.sin(a)) * r
                ring.append(len(bark_verts))
                bark_verts.append((p.x, p.y, p.z))
            ring_indices.append((ring, t))

        for ri in range(len(ring_indices) - 1):
            r0, t0 = ring_indices[ri]
            r1, t1 = ring_indices[ri + 1]
            for s in range(sides):
                sn = (s + 1) % sides
                bark_faces.append((r0[s], r0[sn], r1[sn], r1[s]))
                u0, u1 = s / sides, (s + 1) / sides
                bark_uvs.append([(u0, t0 * 2.0), (u1, t0 * 2.0), (u1, t1 * 2.0), (u0, t1 * 2.0)])

    # 11 clustered root bases along 5.4 m continuous irregular hedgerow
    n_roots = 11
    for ri in range(n_roots):
        u_pos = (ri / (n_roots - 1)) - 0.5  # -0.5 .. +0.5
        ry = u_pos * 5.00 + rng.uniform(-0.14, 0.14)
        rx = rng.uniform(-0.38, 0.38)
        end_taper = 1.0 - 0.20 * (abs(u_pos) * 2.0) ** 1.7
        n_stems = rng.randint(3, 4)

        for si in range(n_stems):
            az = rng.uniform(0.0, math.tau)
            lean = rng.uniform(0.28, 0.65)
            stem_h = rng.uniform(0.88, 1.30) * end_taper
            p0 = Vector((rx + rng.uniform(-0.08, 0.08), ry + rng.uniform(-0.08, 0.08), 0.0))
            d0 = Vector((math.cos(az) * lean, math.sin(az) * lean * 0.72, 1.0)).normalized()
            pts = [p0]
            cur = p0.copy()
            d = d0.copy()
            for step in range(4):
                d = (d + Vector((rng.uniform(-0.22, 0.22), rng.uniform(-0.22, 0.22), rng.uniform(-0.05, 0.14)))).normalized()
                cur = cur + d * (stem_h / 4.0)
                cur.x = max(-0.92, min(0.92, cur.x))
                cur.y = max(-2.72, min(2.72, cur.y))
                cur.z = max(0.12, min(1.34, cur.z))
                pts.append(cur.copy())
                twig_anchors.append((cur.copy(), d.copy(), rng.uniform(0.85, 1.25)))
            add_tapered_branch(pts, rng.uniform(0.028, 0.040), 0.010, sides=6)

            # Secondary diverging woody twigs off upper-mid stem
            for bi in range(2):
                origin = pts[rng.randint(1, 3)]
                baz = rng.uniform(0.0, math.tau)
                bd = Vector((math.cos(baz) * 0.85, math.sin(baz) * 0.75, rng.uniform(0.20, 0.72))).normalized()
                tpts = [origin.copy()]
                tc = origin.copy()
                for ts in range(2):
                    bd = (bd + Vector((rng.uniform(-0.25, 0.25), rng.uniform(-0.25, 0.25), rng.uniform(-0.1, 0.15)))).normalized()
                    tc = tc + bd * rng.uniform(0.20, 0.34)
                    tc.x = max(-0.98, min(0.98, tc.x))
                    tc.y = max(-2.80, min(2.80, tc.y))
                    tc.z = max(0.16, min(1.38, tc.z))
                    tpts.append(tc.copy())
                    twig_anchors.append((tc.copy(), bd.copy(), rng.uniform(0.80, 1.20)))
                add_tapered_branch(tpts, 0.015, 0.006, sides=5)

    bark_obj = add_mesh("Brush_WoodyStems", bark_verts, bark_faces, m_bark, smooth=True, auto_uv_tile=None, fix_normals=False)
    bm = bark_obj.data
    buv = bm.uv_layers.new(name="UVMap").data
    for poly, quad_uv in zip(bm.polygons, bark_uvs):
        for li, uv in zip(poly.loop_indices, quad_uv):
            buv[li].uv = uv

    # 2) Build 420+ Varied Angled Criss-Crossing Botanical Leaf Sprigs (Real 3D Oval Leaves!)
    # Each sprig has 4 arched, folded 6-vertex botanical leaves mapped strictly inside verified leaf islands!
    leaf_verts = []
    leaf_faces = []
    leaf_uvs = []

    def add_leaf_blade(base: Vector, forward: Vector, up: Vector, length: float, width: float, uv_island):
        fwd = forward.normalized()
        right = fwd.cross(up)
        if right.length < 1e-4:
            right = fwd.cross(Vector((1.0, 0.0, 0.0)))
        right.normalize()
        up_n = right.cross(fwd).normalized()

        # 6-vertex tapered arched botanical leaf (base, mid-L, mid-R, upper-L, upper-R, tip)
        # Slight upward V-fold across width + gentle downward arch toward tip
        p0 = base
        p1 = base + fwd * (length * 0.36) - right * (width * 0.50) + up_n * (length * 0.07)
        p2 = base + fwd * (length * 0.36) + right * (width * 0.50) + up_n * (length * 0.07)
        p3 = base + fwd * (length * 0.72) - right * (width * 0.38) + up_n * (length * 0.04)
        p4 = base + fwd * (length * 0.72) + right * (width * 0.38) + up_n * (length * 0.04)
        p5 = base + fwd * length - up_n * (length * 0.08)

        idx = len(leaf_verts)
        for p in (p0, p1, p2, p3, p4, p5):
            leaf_verts.append((p.x, p.y, p.z))

        uc, vc, ru, rv = uv_island
        # Map 6 leaf vertices neatly inside the verified opaque green leaf ellipse!
        u_pts = [
            (uc - ru * 0.85, vc),
            (uc - ru * 0.22, vc - rv * 0.76),
            (uc - ru * 0.22, vc + rv * 0.76),
            (uc + ru * 0.38, vc - rv * 0.62),
            (uc + ru * 0.38, vc + rv * 0.62),
            (uc + ru * 0.85, vc),
        ]
        # 3 clean faces (base tri, mid quad, tip tri)
        tris = [
            (idx + 0, idx + 2, idx + 1),
            (idx + 1, idx + 2, idx + 4, idx + 3),
            (idx + 3, idx + 4, idx + 5),
        ]
        uv_tris = [
            (u_pts[0], u_pts[2], u_pts[1]),
            (u_pts[1], u_pts[2], u_pts[4], u_pts[3]),
            (u_pts[3], u_pts[4], u_pts[5]),
        ]
        leaf_faces.extend(tris)
        leaf_uvs.extend(uv_tris)

    # Generate 560 leaf sprig clusters around all twig anchors (dense wild hedgerow + low undergrowth!)
    n_clusters = 560
    for ci in range(n_clusters):
        anchor_pos, anchor_dir, sc = twig_anchors[ci % len(twig_anchors)]
        offset = Vector((rng.uniform(-0.22, 0.22), rng.uniform(-0.24, 0.24), rng.uniform(-0.20, 0.16)))
        cpos = anchor_pos + offset
        cpos.x = max(-1.02, min(1.02, cpos.x))
        cpos.y = max(-2.82, min(2.82, cpos.y))
        cpos.z = max(0.12, min(1.40, cpos.z))

        # 4 criss-crossing angled botanical leaves per cluster (~1,760 crisp 3D leaves total!)
        base_yaw = rng.uniform(0.0, math.tau)
        for li in range(4):
            yaw = base_yaw + li * (math.tau / 4.0) + rng.uniform(-0.35, 0.35)
            pitch = rng.uniform(-0.45, 0.68)
            fwd = Vector((math.cos(yaw) * math.cos(pitch), math.sin(yaw) * math.cos(pitch), math.sin(pitch)))
            roll = rng.uniform(-0.55, 0.55)
            up = Vector((math.sin(roll) * 0.4, math.cos(roll) * 0.4, 1.0)).normalized()
            l_len = rng.uniform(0.14, 0.23) * sc
            l_wid = l_len * rng.uniform(0.46, 0.64)
            island = VERIFIED_LEAF_UV_ISLANDS[rng.randrange(len(VERIFIED_LEAF_UV_ISLANDS))]
            add_leaf_blade(cpos + fwd * rng.uniform(0.0, 0.04), fwd, up, l_len, l_wid, island)

    leaf_obj = add_mesh("Brush_LeafCanopy", leaf_verts, leaf_faces, m_leaves, smooth=True, auto_uv_tile=None, fix_normals=False)
    lm = leaf_obj.data
    luv = lm.uv_layers.new(name="UVMap").data
    for poly, f_uv in zip(lm.polygons, leaf_uvs):
        for li, uv in zip(poly.loop_indices, f_uv):
            luv[li].uv = uv

    dims = ground_and_center_parts(center_xy=True)
    return dims


# =============================================================================
# 6. SM_Cornfield (~6.0m Y, 4.6m X, 1.85m Z)
# =============================================================================

def build_cornfield(tex: dict[str, Path]):
    reset_scene()
    rng = random.Random(9041)

    m_stalk = make_pbr_mat("M_Corn_Stalk", (0.34, 0.44, 0.17), metal=0.0, rough=0.78, tex_path=tex["corn_leaf"])
    m_leaf = make_pbr_mat("M_Corn_Leaf", (0.38, 0.49, 0.19), metal=0.0, rough=0.66, tex_path=tex["corn_leaf"], double_sided=True)
    m_husk = make_pbr_mat("M_Corn_Husk", (0.74, 0.68, 0.40), metal=0.0, rough=0.84, tex_path=tex["corn_husk"])
    m_tassel = make_pbr_mat("M_Corn_Tassel", (0.80, 0.72, 0.44), metal=0.0, rough=0.88, tex_path=tex["corn_husk"])
    m_soil = make_pbr_mat("M_Corn_SoilRidge", (0.34, 0.28, 0.20), metal=0.0, rough=0.95, tex_path=tex["furrow_soil"])

    # 4 neat natural agricultural rows spaced 1.15m apart across X (walkable furrows between rows!)
    row_xs = [-1.725, -0.575, 0.575, 1.725]

    # Soft low organically tapered earth mounds beneath each row (blend smoothly into terrain!)
    for ri, rx in enumerate(row_xs):
        ridge_rings = []
        for y, hw, h in [
            (-2.96, 0.10, 0.004),
            (-2.62, 0.30, 0.048),
            (0.00, 0.32, 0.052),
            (2.62, 0.30, 0.048),
            (2.96, 0.10, 0.004),
        ]:
            ridge_rings.append([
                (rx - hw, y, 0.0),
                (rx - hw * 0.45, y, h),
                (rx + hw * 0.45, y, h),
                (rx + hw, y, 0.0),
            ])
        add_loft(f"SoilRidge_{ri}", ridge_rings, m_soil, cap_start=True, cap_end=True, smooth=True, tile=1.2)

    # Batch all stalks, arching maize leaf ribbons, corn ears, and tassels into clean meshes per material!
    stalk_v, stalk_f, stalk_uv = [], [], []
    leaf_v, leaf_f, leaf_uv = [], [], []
    ear_v, ear_f, ear_uv = [], [], []
    tassel_v, tassel_f, tassel_uv = [], [], []

    def add_tube(v_list, f_list, uv_list, pts, radii, sides=6):
        rings = []
        n = len(pts)
        for pi, (pt, rad) in enumerate(zip(pts, radii)):
            t = pi / max(n - 1, 1)
            tang = (pts[pi + 1] - pt) if pi < n - 1 else (pt - pts[pi - 1])
            tang.normalize()
            ref = Vector((1.0, 0.0, 0.0)) if abs(tang.z) > 0.9 else Vector((0.0, 0.0, 1.0))
            su = tang.cross(ref).normalized()
            sv = tang.cross(su).normalized()
            ring = []
            for s in range(sides):
                a = s * math.tau / sides
                p = pt + (su * math.cos(a) + sv * math.sin(a)) * rad
                ring.append(len(v_list))
                v_list.append((p.x, p.y, p.z))
            rings.append((ring, t))
        for ri in range(len(rings) - 1):
            r0, t0 = rings[ri]
            r1, t1 = rings[ri + 1]
            for s in range(sides):
                sn = (s + 1) % sides
                f_list.append((r0[s], r0[sn], r1[sn], r1[s]))
                uv_list.append([(s / sides, t0), ((s + 1) / sides, t0), ((s + 1) / sides, t1), (s / sides, t1)])

    def add_maize_leaf(origin: Vector, az: float, length: float, max_w: float, lift: float, droop: float):
        """Broad curved multi-segment arching/drooping maize leaf blade with central midrib crease."""
        dir_xy = Vector((math.cos(az), math.sin(az), 0.0))
        side_xy = Vector((-math.sin(az), math.cos(az), 0.0))
        segs = 5
        rows = []
        # Cross-section: left edge, center midrib (slightly lower V-trough), right edge
        for si in range(segs + 1):
            t = si / segs
            # Parabolic arch up then graceful droop down!
            dist = length * (t * 0.94)
            z_off = length * (lift * t - droop * (t ** 2.15))
            # Broad near base-mid, gracefully tapering to sharp tip
            w = max_w * math.sin(math.pow(t, 0.65) * math.pi * 0.92 + 0.08) * (1.0 - 0.88 * (t ** 2.6))
            crease = w * 0.14
            # Slight organic lateral wave
            sway = side_xy * (0.04 * math.sin(t * math.pi) * (1.0 if az > math.pi else -1.0))
            center = origin + dir_xy * dist + Vector((0.0, 0.0, z_off)) + sway
            if si == segs:
                tip_idx = len(leaf_v)
                leaf_v.append((center.x, center.y, center.z))
                rows.append((tip_idx, tip_idx, tip_idx, t))
            else:
                il = len(leaf_v)
                leaf_v.append((*(center - side_xy * w + Vector((0.0, 0.0, crease))),))
                ic = len(leaf_v)
                leaf_v.append((*(center),))
                ir = len(leaf_v)
                leaf_v.append((*(center + side_xy * w + Vector((0.0, 0.0, crease))),))
                rows.append((il, ic, ir, t))

        for si in range(segs):
            l0, c0, r0, t0 = rows[si]
            l1, c1, r1, t1 = rows[si + 1]
            if si == segs - 1:
                leaf_f.append((l0, c0, c1))
                leaf_uv.append([(0.05, t0), (0.50, t0), (0.50, 1.0)])
                leaf_f.append((c0, r0, c1))
                leaf_uv.append([(0.50, t0), (0.95, t0), (0.50, 1.0)])
            else:
                leaf_f.append((l0, c0, c1, l1))
                leaf_uv.append([(0.05, t0), (0.50, t0), (0.50, t1), (0.05, t1)])
                leaf_f.append((c0, r0, r1, c1))
                leaf_uv.append([(0.50, t0), (0.95, t0), (0.95, t1), (0.50, t1)])

    def add_corn_ear(origin: Vector, az: float, scale: float):
        """Pale-husked corn cob tucked at ~26 deg upward angle in leaf axil."""
        d = Vector((math.cos(az) * 0.44, math.sin(az) * 0.44, 0.90)).normalized()
        el = 0.24 * scale
        pts = [origin + d * (el * t) for t in (0.0, 0.22, 0.55, 0.82, 1.0)]
        rads = [0.018 * scale, 0.036 * scale, 0.038 * scale, 0.025 * scale, 0.008 * scale]
        add_tube(ear_v, ear_f, ear_uv, pts, rads, sides=7)

    def add_tassel_crown(top: Vector, lean_dir: Vector, scale: float):
        """Feathery pale-gold maize tassel crown (central spike + 5 slender arching panicle branches)."""
        # Central spike
        c_pts = [top + Vector((0, 0, 0.0)), top + lean_dir * 0.02 + Vector((0, 0, 0.11 * scale)), top + lean_dir * 0.04 + Vector((0, 0, 0.22 * scale))]
        add_tube(tassel_v, tassel_f, tassel_uv, c_pts, [0.011 * scale, 0.008 * scale, 0.003 * scale], sides=5)
        # 5 slender arching lateral panicle fingers
        base_az = rng.uniform(0.0, math.tau)
        for bi in range(5):
            a = base_az + bi * (math.tau / 5.0) + rng.uniform(-0.2, 0.2)
            b_len = rng.uniform(0.11, 0.17) * scale
            b0 = top + Vector((0.0, 0.0, rng.uniform(0.01, 0.06) * scale))
            b1 = b0 + Vector((math.cos(a) * b_len * 0.55, math.sin(a) * b_len * 0.55, b_len * 0.52))
            b2 = b0 + Vector((math.cos(a) * b_len, math.sin(a) * b_len, b_len * 0.18))
            add_tube(tassel_v, tassel_f, tassel_uv, [b0, b1, b2], [0.006 * scale, 0.005 * scale, 0.002 * scale], sides=4)

    stalks_per_row = 15
    for ri, rx in enumerate(row_xs):
        for si in range(stalks_per_row):
            ty = si / (stalks_per_row - 1) - 0.5  # -0.5 .. +0.5
            sy = ty * 5.42 + rng.uniform(-0.11, 0.11)
            sx = rx + rng.uniform(-0.08, 0.08)
            h = rng.uniform(1.38, 1.72)
            lean_az = rng.uniform(0.0, math.tau)
            lean_amt = rng.uniform(0.03, 0.11)
            lean_vec = Vector((math.cos(lean_az) * lean_amt, math.sin(lean_az) * lean_amt, 0.0))

            # Segmented jointed stalk (5 nodes)
            s_pts = []
            s_rads = []
            for ni in range(6):
                t = ni / 5.0
                p = Vector((sx, sy, 0.03 + h * t)) + lean_vec * (t ** 1.6)
                s_pts.append(p)
                s_rads.append(0.022 * (1.0 - 0.52 * t))
            add_tube(stalk_v, stalk_f, stalk_uv, s_pts, s_rads, sides=6)

            # 6 broad arching maize leaf blades spiraling naturally up the stalk!
            base_az = rng.uniform(0.0, math.tau)
            for li in range(6):
                t_h = 0.18 + li * 0.135 + rng.uniform(-0.025, 0.025)
                orig = Vector((sx, sy, 0.03 + h * t_h)) + lean_vec * (t_h ** 1.6)
                az = base_az + li * 2.38 + rng.uniform(-0.22, 0.22)  # golden-angle spiral!
                l_len = rng.uniform(0.48, 0.68) * (1.0 - 0.20 * abs(t_h - 0.52))
                l_wid = rng.uniform(0.092, 0.122)
                add_maize_leaf(orig, az, l_len, l_wid, lift=rng.uniform(0.46, 0.68), droop=rng.uniform(0.72, 0.98))

            # 1-2 pale-husked corn ears tucked at mid-height
            n_ears = 2 if rng.random() < 0.45 else 1
            for ei in range(n_ears):
                te = 0.46 + ei * 0.13 + rng.uniform(-0.04, 0.04)
                e_orig = Vector((sx, sy, 0.04 + h * te)) + lean_vec * (te ** 1.6)
                add_corn_ear(e_orig, base_az + ei * 2.6 + 0.6, rng.uniform(0.88, 1.15))

            # Pale-gold feathery tassel crown at top!
            add_tassel_crown(s_pts[-1], lean_vec.normalized() if lean_vec.length > 1e-4 else Vector((1, 0, 0)), rng.uniform(0.85, 1.18))

    def finish_batch(name, verts, faces, uvs, mat):
        obj = add_mesh(name, verts, faces, mat, smooth=True, auto_uv_tile=None, fix_normals=False)
        me = obj.data
        uvl = me.uv_layers.new(name="UVMap").data
        for poly, fuv in zip(me.polygons, uvs):
            for li, uv in zip(poly.loop_indices, fuv):
                uvl[li].uv = uv
        return obj

    finish_batch("Corn_Stalks", stalk_v, stalk_f, stalk_uv, m_stalk)
    finish_batch("Corn_Leaves", leaf_v, leaf_f, leaf_uv, m_leaf)
    finish_batch("Corn_Ears", ear_v, ear_f, ear_uv, m_husk)
    finish_batch("Corn_Tassels", tassel_v, tassel_f, tassel_uv, m_tassel)

    dims = ground_and_center_parts(center_xy=True)
    return dims


# =============================================================================
# Single-Mesh GLB Export & Studio Rendering
# =============================================================================

def export_single_mesh_glb(name: str, out_glb: Path) -> tuple[int, int]:
    """Evaluate all modifiers, join PARTS into ONE single-mesh object at (0,0,0), export GLB."""
    deps = bpy.context.evaluated_depsgraph_get()
    temp_objs = []
    for o in PARTS:
        if o.type != "MESH" or not o.data or len(o.data.polygons) == 0:
            continue
        eval_obj = o.evaluated_get(deps)
        mesh_data = bpy.data.meshes.new_from_object(eval_obj, preserve_all_data_layers=True, depsgraph=deps)
        mesh_data.transform(o.matrix_world)
        tmp = bpy.data.objects.new(f"__EXP_{name}_{len(temp_objs)}", mesh_data)
        bpy.context.scene.collection.objects.link(tmp)
        temp_objs.append(tmp)

    bpy.ops.object.select_all(action="DESELECT")
    for t in temp_objs:
        t.select_set(True)
    bpy.context.view_layer.objects.active = temp_objs[0]
    if len(temp_objs) > 1:
        bpy.ops.object.join()
    joined = bpy.context.active_object
    joined.name = name
    joined.data.name = name

    tris = sum(len(p.vertices) - 2 for p in joined.data.polygons)
    mats = len(joined.data.materials)

    bpy.ops.export_scene.gltf(
        filepath=str(out_glb),
        use_selection=True,
        export_format="GLB",
        export_apply=True,
        export_animations=False,
        export_materials="EXPORT",
    )

    me_rm = joined.data
    bpy.data.objects.remove(joined, do_unlink=True)
    bpy.data.meshes.remove(me_rm, do_unlink=True)
    return tris, mats


def aim(obj, target):
    d = Vector(target) - obj.location
    obj.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()


def setup_studio(samples: int = 20):
    scene = bpy.context.scene
    # Bright natural daylight sky backdrop
    world = bpy.data.worlds.new("StudioWorld")
    scene.world = world
    world.use_nodes = True
    wn = world.node_tree.nodes
    bg = wn.get("Background")
    bg.inputs["Color"].default_value = (0.72, 0.77, 0.84, 1.0)
    bg.inputs["Strength"].default_value = 0.85

    # Neutral matte battlefield dirt/stone turntable plinth floor at Z = 0
    bpy.ops.mesh.primitive_plane_add(size=36.0, location=(0.0, 0.0, -0.003))
    floor = bpy.context.object
    floor.name = "__StudioFloor"
    fm = bpy.data.materials.new("__StudioFloorMat")
    fm.use_nodes = True
    bsdf = fm.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (0.36, 0.34, 0.30, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.94
    floor.data.materials.append(fm)

    # Warm sun key + cool sky fill + subtle rim
    sun_d = bpy.data.lights.new("SunKey", "SUN")
    sun_d.energy = 3.8
    sun_d.angle = math.radians(2.5)
    sun_d.color = (1.0, 0.96, 0.89)
    sun = bpy.data.objects.new("SunKey", sun_d)
    bpy.context.collection.objects.link(sun)
    sun.location = (8.0, 6.0, 11.0)
    aim(sun, (0.0, 0.0, 0.8))

    fill_d = bpy.data.lights.new("SkyFill", "AREA")
    fill_d.energy = 180.0
    fill_d.size = 9.0
    fill_d.color = (0.82, 0.90, 1.0)
    fill = bpy.data.objects.new("SkyFill", fill_d)
    bpy.context.collection.objects.link(fill)
    fill.location = (-7.0, -5.0, 6.5)
    aim(fill, (0.0, 0.0, 0.8))

    cam_d = bpy.data.cameras.new("StudioCam")
    cam_d.lens = 48.0
    cam = bpy.data.objects.new("StudioCam", cam_d)
    bpy.context.collection.objects.link(cam)
    scene.camera = cam

    scene.render.engine = "CYCLES"
    scene.cycles.samples = samples
    scene.cycles.use_denoising = True
    try:
        prefs = bpy.context.preferences.addons["cycles"].preferences
        prefs.compute_device_type = "OPTIX"
        prefs.get_devices()
        gpu = [d for d in prefs.devices if d.type == "OPTIX"]
        for d in prefs.devices:
            d.use = d in gpu
        if gpu:
            scene.cycles.device = "GPU"
    except (TypeError, RuntimeError, KeyError):
        pass

    scene.render.resolution_x = 800
    scene.render.resolution_y = 600
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.view_settings.view_transform = "AgX"
    scene.render.film_transparent = False
    return scene, cam


def render_two_view_sheet(name: str, label: str, dims, cam_dist: float, samples: int) -> Path:
    scene, cam = setup_studio(samples=samples)
    target = (0.0, 0.0, dims[2] * 0.44)

    views = [
        ("front_34", (cam_dist * 0.78, cam_dist * 0.72, cam_dist * 0.48)),
        ("rear_34", (-cam_dist * 0.82, -cam_dist * 0.66, cam_dist * 0.42)),
    ]
    panel_paths = []
    for tag, loc in views:
        cam.location = loc
        aim(cam, target)
        p = REVIEW / f"_{name}_{tag}.png"
        scene.render.filepath = str(p)
        bpy.ops.render.render(write_still=True)
        panel_paths.append(p)

    # Combine both views side-by-side into a crisp labelled studio review PNG
    im0 = Image.open(panel_paths[0]).convert("RGB")
    im1 = Image.open(panel_paths[1]).convert("RGB")
    w, h = im0.size
    header_h = 42
    sheet = Image.new("RGB", (w * 2 + 12, h + header_h), (24, 26, 29))
    sheet.paste(im0, (0, header_h))
    sheet.paste(im1, (w + 12, header_h))

    draw = ImageDraw.Draw(sheet)
    title = f"{label}  |  {dims[0]:.2f}m X  x  {dims[1]:.2f}m Y  x  {dims[2]:.2f}m Z   [Left: Front 3/4 (+X,+Y)   Right: Rear 3/4 (-X,-Y)]"
    draw.text((16, 12), title, fill=(235, 238, 242))

    out_path = REVIEW / f"{name}_review.png"
    sheet.save(out_path)
    for p in panel_paths:
        p.unlink(missing_ok=True)
    return out_path


def build_contact_sheet(review_paths: list[Path]) -> Path:
    """Combine all 6 review sheets into a 2x3 overview contact sheet."""
    ims = [Image.open(p).convert("RGB") for p in review_paths if p.is_file()]
    if not ims:
        return REVIEW / "cover_props_contact_sheet.png"
    tw, th = 900, 360
    cols = 2
    rows = (len(ims) + 1) // 2
    sheet = Image.new("RGB", (cols * tw + 24, rows * th + 24), (18, 20, 22))
    for i, im in enumerate(ims):
        r, c = divmod(i, cols)
        resized = im.resize((tw - 12, th - 12), Image.Resampling.LANCZOS)
        sheet.paste(resized, (12 + c * tw, 12 + r * th))
    out = REVIEW / "cover_props_contact_sheet.png"
    sheet.save(out)
    return out


# =============================================================================
# Main Entry Point
# =============================================================================

PROPS = [
    ("hilux", "SM_Wreck_Hilux", "Burned-out Toyota Hilux Technical", build_wreck_hilux, 7.2),
    ("t72", "SM_Wreck_T72", "Knocked-out Soviet T-72 MBT", build_wreck_t72, 10.6),
    ("bmp2", "SM_Wreck_BMP2", "Destroyed Soviet BMP-2 IFV", build_wreck_bmp2, 9.8),
    ("camonet", "SM_CamoNet", "Draped Military Camouflage Net Blind", build_camo_net, 8.6),
    ("brush", "SM_DenseBrush", "Leafy Woodland Hedgerow / Dense Brush", build_dense_brush, 7.2),
    ("cornfield", "SM_Cornfield", "Walkable Rural Cornfield (4 Rows)", build_cornfield, 9.2),
]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--only", nargs="*", help="Subset of keys: hilux t72 bmp2 camonet brush cornfield")
    parser.add_argument("--samples", type=int, default=20, help="Cycles studio review samples")
    parser.add_argument("--skip-render", action="store_true")
    args = parser.parse_args()

    ASSETS.mkdir(parents=True, exist_ok=True)
    REVIEW.mkdir(parents=True, exist_ok=True)
    bpy.context.preferences.filepaths.save_version = 0

    tex = generate_textures()
    selected = set(args.only) if args.only else {k for k, *_ in PROPS}

    manifest = []
    review_paths = []
    for key, mesh_name, label, builder, cam_dist in PROPS:
        if key not in selected:
            existing_rev = REVIEW / f"{mesh_name}_review.png"
            if existing_rev.is_file():
                review_paths.append(existing_rev)
            continue

        print(f"\n=== Building {mesh_name} ({label}) ===", flush=True)
        dims = builder(tex)

        blend_path = ASSETS / f"{mesh_name}.blend"
        glb_path = ASSETS / f"{mesh_name}.glb"
        tris, mats = export_single_mesh_glb(mesh_name, glb_path)
        bpy.ops.wm.save_as_mainfile(filepath=str(blend_path))

        entry = {
            "name": mesh_name,
            "label": label,
            "dims_m": {"x": round(dims[0], 3), "y": round(dims[1], 3), "z": round(dims[2], 3)},
            "triangles": tris,
            "materials": mats,
            "glb": str(glb_path.relative_to(ROOT)).replace("\\", "/"),
            "blend": str(blend_path.relative_to(ROOT)).replace("\\", "/"),
        }
        print(f"  Exported {glb_path.name}: {dims[0]:.2f}m(X) x {dims[1]:.2f}m(Y) x {dims[2]:.2f}m(Z), {tris} tris, {mats} mats", flush=True)

        if not args.skip_render:
            rev = render_two_view_sheet(mesh_name, label, dims, cam_dist, args.samples)
            entry["review"] = str(rev.relative_to(ROOT)).replace("\\", "/")
            review_paths.append(rev)
            print(f"  Rendered studio review: {rev.name}", flush=True)

        manifest.append(entry)

    if not args.skip_render and review_paths:
        cs = build_contact_sheet(review_paths)
        print(f"\nContact sheet saved: {cs}", flush=True)

    info_path = ASSETS / "cover-props-info.json"
    info_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print("\nCover & concealment 3D asset generation complete!", flush=True)


if __name__ == "__main__":
    main()
