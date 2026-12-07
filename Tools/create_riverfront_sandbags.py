"""Generate realistic, organically stacked Sandbag Emplacement meshes (Intact, Damaged, Destroyed).

Modeled directly after archived military sandbag references:
  - ReferenceArchive/Riverfront/CoverProps/references/sandbag_ref_01_irregular_stack.jpg
  - ReferenceArchive/Riverfront/CoverProps/references/sandbag_ref_02_burlap_weave_seams.jpg
  - ReferenceArchive/Riverfront/CoverProps/references/sandbag_ref_03_soldiers_firing_emplacement.jpg

Run with:
  Intermediate\\ApacheArtPython\\Scripts\\python.exe Tools\\create_riverfront_sandbags.py

Canonical coordinates:
  - Metres, Z-up, origin at bottom-center (0, 0, 0), ground contact Z = 0.
  - Parapet faces +X (enemy side); angled flank wings wrap back toward -X (defender bay).
  - Exports GLBs to SourceAssets/Riverfront/CoverProps/ and Cycles studio review PNGs to
    ReferenceArchive/Riverfront/CoverProps/studio-reviews/.
"""

import math
import random
from pathlib import Path

import bpy
import bmesh
import numpy as np
from mathutils import Euler, Vector

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "SourceAssets/Riverfront/CoverProps"
TEX_DIR = ASSETS / "Textures"
REVIEW = ROOT / "ReferenceArchive/Riverfront/CoverProps/studio-reviews"


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def _save_np_image(name: str, rgba: np.ndarray, path: Path, is_data: bool = False) -> bpy.types.Image:
    """Create a Blender image from an HxWx4 float32 [0..1] numpy array, save PNG, and pack for glTF."""
    h, w, _ = rgba.shape
    path.parent.mkdir(parents=True, exist_ok=True)
    img = bpy.data.images.new(name=name, width=w, height=h, alpha=True, float_buffer=False)
    img.colorspace_settings.name = "Non-Color" if is_data else "sRGB"
    img.pixels.foreach_set(rgba.astype(np.float32).ravel())
    img.filepath_raw = str(path)
    img.file_format = "PNG"
    img.save()
    img.pack()
    return img


def generate_pbr_textures() -> dict[str, bpy.types.Image]:
    """Generate 1024x1024 coarse woven jute/burlap & weathered timber albedo + normal PNGs."""
    n = 1024
    u = np.linspace(0.0, 1.0, n, endpoint=False, dtype=np.float32)
    v = np.linspace(0.0, 1.0, n, endpoint=False, dtype=np.float32)
    uu, vv = np.meshgrid(u, v)

    rng = np.random.default_rng(7719)

    # Authentic coarse jute burlap: ~88 threads across 1024 px (~11.6 px/thread) with organic yarn slub
    threads = 88.0
    freq = threads * 2.0 * math.pi

    # Per-thread slub/thickness irregularity so the fabric looks hand-woven, not synthetic plastic
    slub_u = rng.uniform(0.82, 1.18, int(threads)).astype(np.float32)
    slub_v = rng.uniform(0.82, 1.18, int(threads)).astype(np.float32)
    idx_u = np.floor(uu * threads).astype(np.int32) % int(threads)
    idx_v = np.floor(vv * threads).astype(np.int32) % int(threads)

    # Slight organic thread waviness
    wobble_u = 0.22 * np.sin(vv * 8.0 * math.pi + 0.6) + 0.12 * np.cos(vv * 18.0 * math.pi)
    wobble_v = 0.22 * np.sin(uu * 8.0 * math.pi - 0.9) + 0.12 * np.cos(uu * 16.0 * math.pi)

    warp_wave = 0.5 + 0.5 * np.cos(uu * freq + wobble_u)
    weft_wave = 0.5 + 0.5 * np.cos(vv * freq + wobble_v)

    # Round yarn cross-section (sharp raised fiber crown, dark pinhole gap between fibers)
    warp_fiber = np.power(np.clip(warp_wave, 0.0, 1.0), 0.72) * slub_u[idx_u]
    weft_fiber = np.power(np.clip(weft_wave, 0.0, 1.0), 0.72) * slub_v[idx_v]

    # Over-under plain weave alternation
    over = ((idx_u + idx_v) & 1).astype(np.float32)
    weave_h = np.where(over > 0.5, np.maximum(warp_fiber, weft_fiber * 0.42), np.maximum(weft_fiber, warp_fiber * 0.42))
    # Dark interstitial pore shadow where both warp and weft dip low
    pore_mask = np.clip((warp_wave + weft_wave) * 0.85, 0.0, 1.0)
    weave_h = np.clip(weave_h * (0.45 + 0.55 * pore_mask), 0.0, 1.15)

    # Subtle fabric wrinkles & dusty soil/chalk mottling (desaturated earthy dust)
    dust_mottle = (
        0.075 * np.sin(uu * 4.0 * math.pi + 0.5) * np.cos(vv * 4.0 * math.pi - 0.8)
        + 0.055 * np.sin(uu * 10.0 * math.pi - 1.4) * np.sin(vv * 8.0 * math.pi + 1.1)
        + 0.035 * np.cos((uu - vv) * 14.0 * math.pi + 0.2)
    ).astype(np.float32)
    fiber_fuzz = rng.normal(0.0, 0.048, (n, n)).astype(np.float32)

    height = np.clip(weave_h * 0.74 + 0.14 + dust_mottle * 0.45 + fiber_fuzz * 0.7, 0.0, 1.0)

    def make_burlap_albedo(base_rgb: tuple[float, float, float]) -> np.ndarray:
        # Sun-bleached dusty straw/khaki jute: raised threads lighter, recessed pores darker
        shade = 0.52 + 0.64 * height
        rgba = np.ones((n, n, 4), dtype=np.float32)
        rgba[..., 0] = np.clip(base_rgb[0] * shade + dust_mottle * 0.12 + fiber_fuzz * 0.05, 0.04, 0.90)
        rgba[..., 1] = np.clip(base_rgb[1] * shade + dust_mottle * 0.11 + fiber_fuzz * 0.045, 0.04, 0.88)
        rgba[..., 2] = np.clip(base_rgb[2] * shade + dust_mottle * 0.08 + fiber_fuzz * 0.035, 0.03, 0.82)
        return rgba

    def height_to_normal(h_map: np.ndarray, strength: float) -> np.ndarray:
        dx = (np.roll(h_map, -1, axis=1) - np.roll(h_map, 1, axis=1)) * strength
        dy = (np.roll(h_map, -1, axis=0) - np.roll(h_map, 1, axis=0)) * strength
        nz = np.ones_like(dx)
        inv = 1.0 / np.sqrt(dx * dx + dy * dy + nz * nz)
        rgba = np.ones((n, n, 4), dtype=np.float32)
        rgba[..., 0] = (-dx * inv) * 0.5 + 0.5
        rgba[..., 1] = (-dy * inv) * 0.5 + 0.5
        rgba[..., 2] = (nz * inv) * 0.5 + 0.5
        return rgba

    # Weathered timber (only used for damaged/destroyed splintered debris)
    grain = (
        0.5
        + 0.26 * np.sin(vv * 36.0 * 2.0 * math.pi + 1.8 * np.sin(uu * 4.0 * math.pi))
        + 0.16 * np.sin(vv * 88.0 * 2.0 * math.pi + 0.7 * np.cos(uu * 6.0 * math.pi))
        + rng.normal(0.0, 0.04, (n, n))
    ).astype(np.float32)
    grain = np.clip(grain, 0.0, 1.0)
    wood_rgba = np.ones((n, n, 4), dtype=np.float32)
    wood_shade = 0.65 + 0.45 * grain
    wood_rgba[..., 0] = np.clip(0.32 * wood_shade, 0.04, 0.82)
    wood_rgba[..., 1] = np.clip(0.25 * wood_shade, 0.04, 0.78)
    wood_rgba[..., 2] = np.clip(0.18 * wood_shade, 0.03, 0.72)

    # Cohesive dusty khaki-grey / sun-bleached jute palette matching Photos 1, 2 & 3 (NO stark olive/brown checkerboard!)
    return {
        "burlap_tan": _save_np_image("T_Sandbag_Burlap_Base", make_burlap_albedo((0.57, 0.51, 0.39)), TEX_DIR / "T_Sandbag_Burlap_Base.png", False),
        "burlap_dark": _save_np_image("T_Sandbag_BurlapDark_Base", make_burlap_albedo((0.49, 0.45, 0.35)), TEX_DIR / "T_Sandbag_BurlapDark_Base.png", False),
        "burlap_warm": _save_np_image("T_Sandbag_BurlapWarm_Base", make_burlap_albedo((0.63, 0.56, 0.43)), TEX_DIR / "T_Sandbag_BurlapWarm_Base.png", False),
        "burlap_normal": _save_np_image("T_Sandbag_Burlap_Normal", height_to_normal(height, 5.2), TEX_DIR / "T_Sandbag_Burlap_Normal.png", True),
        "timber_base": _save_np_image("T_Sandbag_Timber_Base", wood_rgba, TEX_DIR / "T_Sandbag_Timber_Base.png", False),
        "timber_normal": _save_np_image("T_Sandbag_Timber_Normal", height_to_normal(grain, 2.8), TEX_DIR / "T_Sandbag_Timber_Normal.png", True),
    }


def make_gltf_pbr_material(
    name: str,
    base_img: bpy.types.Image | None,
    normal_img: bpy.types.Image | None,
    rough: float,
    fallback_rgb: tuple[float, float, float] = (0.08, 0.075, 0.065),
    normal_strength: float = 1.0,
) -> bpy.types.Material:
    """Strictly glTF-2.0-compliant Principled BSDF (direct Image -> Base Color & Normal)."""
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Roughness"].default_value = rough
    if "Specular IOR Level" in bsdf.inputs:
        bsdf.inputs["Specular IOR Level"].default_value = 0.12
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    if base_img is not None:
        tex_base = nt.nodes.new("ShaderNodeTexImage")
        tex_base.image = base_img
        nt.links.new(tex_base.outputs["Color"], bsdf.inputs["Base Color"])
    else:
        bsdf.inputs["Base Color"].default_value = (*fallback_rgb, 1.0)

    if normal_img is not None:
        tex_norm = nt.nodes.new("ShaderNodeTexImage")
        tex_norm.image = normal_img
        norm_map = nt.nodes.new("ShaderNodeNormalMap")
        norm_map.inputs["Strength"].default_value = normal_strength
        nt.links.new(tex_norm.outputs["Color"], norm_map.inputs["Color"])
        nt.links.new(norm_map.outputs["Normal"], bsdf.inputs["Normal"])

    return mat


def create_organic_sandbag(
    name: str,
    loc: Vector,
    rot: Euler,
    size: Vector,
    mat: bpy.types.Material,
    seed: int,
    drape_arch: float = 0.0,
    slope_z: float = 0.0,
    asym_fill: float = 0.0,
) -> bpy.types.Object:
    """Create a heavy, slumped, hand-filled military burlap sandbag with prominent stitched edge seams & drape."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.subdivide_edges(bm, edges=list(bm.edges), cuts=7, use_grid_fill=True)

    rng = random.Random(seed)
    hx, hy, hz = size.x, size.y, size.z
    p1 = rng.uniform(0.0, 6.28)
    p2 = rng.uniform(0.0, 6.28)
    p3 = rng.uniform(0.0, 6.28)
    # Randomize which end is the folded/tied throat (+1 or -1)
    mouth_sign = 1.0 if rng.random() > 0.5 else -1.0
    # Slight lateral banana bend along Y so stacked bags nest organically
    bend_x = rng.uniform(-0.045, 0.045)

    for v in bm.verts:
        x = v.co.x * 2.0  # [-1, 1] depth
        y = v.co.y * 2.0  # [-1, 1] length
        z = v.co.z * 2.0  # [-1, 1] height

        ax, ay, az = abs(x), abs(y), abs(z)

        # Asymmetric sand fill: one half slightly plumper, the tied/folded end flatter and pinched
        fill_grad = 1.0 + asym_fill * y
        mouth_y = y * mouth_sign  # +1 is tied/folded end, -1 is sewn flat bottom
        mouth_taper = 1.0 - 0.42 * max(0.0, mouth_y - 0.45) ** 1.6
        sewn_end_taper = 1.0 - 0.24 * max(0.0, -mouth_y - 0.55) ** 2.0

        # Soft rectangular pillow profile (flatter bottom, slumped heavy belly, pinched ends)
        edge_round_xy = 1.0 - 0.16 * (ax ** 3) * (ay ** 3)
        edge_round_z = 1.0 - 0.26 * (ax ** 3.2) - 0.24 * (ay ** 3.2)
        if z < 0.0:
            z_shaped = z * 0.88  # flattened weight-bearing underside
        else:
            z_shaped = z * (0.92 + 0.16 * (1.0 - ax * ax) * (1.0 - ay * ay))

        # Prominent stitched side-seam lip / welt running around the perimeter at z ~ 0 (very clear in Ref Photo 2!)
        seam_band = math.exp(-(z * z) * 95.0)
        seam_welt = 0.055 * seam_band * max(ax, ay)
        # Flared cloth corner "ears" at the 4 corners of the bag
        corner_ear = 0.12 * (ax ** 2) * (ay ** 4) * math.exp(-(z * z) * 28.0)
        # Subtle tied-throat cinch near mouth end
        throat_pinch = -0.14 * math.exp(-((mouth_y - 0.82) ** 2) * 38.0)

        # Cloth folds, dimples & hand-packed sand lumps
        lump = (
            0.036 * math.sin(x * 4.4 + p1) * math.cos(y * 3.8 + p2)
            + 0.022 * math.cos(x * 8.2 - p2) * math.sin(y * 7.5 + p3)
        )
        end_fold = 0.028 * (ay ** 2.5) * math.sin(math.atan2(z, x + 1e-5) * 6.0 + p1)

        nx = (
            x * edge_round_xy * (1.0 + 0.12 * (1.0 - z) * 0.5) * (1.0 + throat_pinch)
            + math.copysign(seam_welt + corner_ear, x)
            + bend_x * (1.0 - ay * ay) * 2.0
            + lump * 0.55
        ) * (hx * 0.5)

        ny = (
            y * edge_round_xy
            + math.copysign(seam_welt * 0.65, y)
            + lump * 0.35
        ) * (hy * 0.5)

        # Gravity drape over lower bags: saddle/arch curvature + local terrain/course slope along Y
        drape_offset = drape_arch * (1.0 - ay * ay) + slope_z * (y * 0.5)
        nz = (
            z_shaped * edge_round_z * fill_grad * mouth_taper * sewn_end_taper
            + lump * 0.30
            + end_fold * 0.35
        ) * (hz * 0.5) + drape_offset

        v.co = Vector((nx, ny, nz))

    # Box-projected UVs scaled so the coarse jute weave is crisp and readable on every face (~1.6 tiles/m)
    uv_layer = bm.loops.layers.uv.verify()
    uv_scale = 1.65
    for f in bm.faces:
        f.smooth = True
        n_abs = Vector((abs(f.normal.x), abs(f.normal.y), abs(f.normal.z)))
        for loop in f.loops:
            co = loop.vert.co
            if n_abs.z >= n_abs.x and n_abs.z >= n_abs.y:
                u_c, v_c = co.x * uv_scale, co.y * uv_scale
            elif n_abs.x >= n_abs.y:
                u_c, v_c = co.y * uv_scale, co.z * uv_scale
            else:
                u_c, v_c = co.x * uv_scale, co.z * uv_scale
            loop[uv_layer].uv = (u_c + p1 * 0.2, v_c + p2 * 0.2)

    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    obj.location = loc
    obj.rotation_euler = rot
    obj.data.materials.append(mat)
    return obj


def _lay_organic_course_wall(
    parts: list[bpy.types.Object],
    rng: random.Random,
    burlap_mats: list[bpy.types.Material],
    y_min: float,
    y_max: float,
    base_x: float,
    num_courses: int,
    batter_per_course: float,
    prefix: str,
    seed_base: int,
    firing_dips: bool = False,
):
    """Stack irregular, organically draped sandbags using a live 1D height profile so bags slump into dips."""
    # Discretize height profile along Y in 5 cm bins
    bins = int((y_max - y_min) / 0.05) + 1
    profile = np.zeros(bins, dtype=np.float32)

    def y_to_idx(y_val: float) -> int:
        return max(0, min(bins - 1, int(round((y_val - y_min) / 0.05))))

    def sample_h(y_val: float) -> float:
        i = y_to_idx(y_val)
        lo = max(0, i - 1)
        hi = min(bins, i + 2)
        return float(np.mean(profile[lo:hi]))

    def deposit_h(y0: float, y1: float, top_z: float):
        i0 = y_to_idx(min(y0, y1))
        i1 = y_to_idx(max(y0, y1))
        for k in range(i0, i1 + 1):
            frac = 0.5 if i1 == i0 else (k - i0) / (i1 - i0)
            # Taper deposit slightly at bag ends so the next course naturally drapes into seams!
            end_dip = 1.0 - 0.14 * ((frac - 0.5) * 2.0) ** 4
            profile[k] = max(profile[k], top_z * end_dip)

    bag_counter = 0
    for course in range(num_courses):
        # Stagger start offset & vary bag widths organically so vertical joints NEVER line up like bricks
        y_cursor = y_min + rng.uniform(0.0, 0.24) + (0.28 if (course % 2 == 1) else 0.0)
        # Keep ends anchored near y_min on odd courses with a shorter starter bag
        if course % 2 == 1 and y_cursor > y_min + 0.18:
            y_cursor = y_min + rng.uniform(0.02, 0.12)

        while y_cursor < y_max - 0.15:
            # Occasional short/thick end-on header bag (~15% chance) just like Ref Photo 1 & 3!
            is_header = (course >= 1) and (rng.random() < 0.16)
            if is_header:
                bag_len = rng.uniform(0.32, 0.42)
                bag_depth = rng.uniform(0.46, 0.56)
                bag_h = rng.uniform(0.145, 0.185)
            else:
                bag_len = rng.uniform(0.48, 0.74)
                bag_depth = rng.uniform(0.35, 0.44)
                bag_h = rng.uniform(0.135, 0.185)

            # Trim last bag in course so wall ends stay tidy yet organic
            rem = y_max - y_cursor
            if rem < bag_len * 0.85:
                if rem < 0.26:
                    break
                bag_len = max(0.30, rem * rng.uniform(0.92, 1.04))

            yc = y_cursor + bag_len * 0.5
            # Slight organic firing-rest dip on the top course so soldiers have natural rifle rests
            if firing_dips and course == num_courses - 1:
                if abs(yc + 0.95) < 0.40 or abs(yc - 0.95) < 0.40:
                    bag_h *= 0.78

            # Sample underlying height at left, center, and right of this bag
            h_left = sample_h(yc - bag_len * 0.36)
            h_mid = sample_h(yc)
            h_right = sample_h(yc + bag_len * 0.36)

            # Compute natural slope & saddle/arch drape so the bag physically conforms to bags beneath it!
            base_z = (h_left + 2.0 * h_mid + h_right) * 0.25
            # Compress slightly into the soft burlap course below (1.5-2.5 cm settling)
            z_center = base_z + bag_h * 0.46 - (0.018 if course > 0 else 0.0)
            slope_z = max(-0.07, min(0.07, (h_right - h_left) * 0.72))
            drape_arch = max(-0.055, min(0.055, (h_mid - 0.5 * (h_left + h_right)) * 0.85 + rng.uniform(-0.018, 0.018)))

            # Organic front-face push/pull (NOT a flat vertical wall!)
            x_pos = base_x + course * batter_per_course + rng.uniform(-0.048, 0.048)
            yaw = rng.uniform(-0.11, 0.11) + (rng.uniform(-0.18, 0.18) if is_header else 0.0)
            roll = rng.uniform(-0.055, 0.055)
            pitch = rng.uniform(-0.045, 0.045)

            mat = burlap_mats[rng.choices([0, 1, 2], weights=[0.48, 0.30, 0.22])[0]]
            parts.append(create_organic_sandbag(
                f"{prefix}_C{course}_{bag_counter}",
                Vector((x_pos, yc, z_center)),
                Euler((roll, pitch, yaw)),
                Vector((bag_depth, bag_len, bag_h)),
                mat,
                seed_base + course * 97 + bag_counter * 13,
                drape_arch=drape_arch,
                slope_z=slope_z,
                asym_fill=rng.uniform(-0.18, 0.18),
            ))
            deposit_h(yc - bag_len * 0.46, yc + bag_len * 0.46, z_center + bag_h * 0.46)
            y_cursor += bag_len * rng.uniform(0.87, 0.96)
            bag_counter += 1


def build_sandbag_variant(stage: int) -> bpy.types.Object:
    clear_scene()
    tex = generate_pbr_textures()
    burlap_mats = [
        make_gltf_pbr_material("M_Sandbag_Burlap", tex["burlap_tan"], tex["burlap_normal"], 0.96, normal_strength=1.0),
        make_gltf_pbr_material("M_Sandbag_BurlapDark", tex["burlap_dark"], tex["burlap_normal"], 0.96, normal_strength=1.0),
        make_gltf_pbr_material("M_Sandbag_BurlapWarm", tex["burlap_warm"], tex["burlap_normal"], 0.95, normal_strength=1.0),
    ]
    mat_wood = make_gltf_pbr_material("M_Sandbag_Timber", tex["timber_base"], tex["timber_normal"], 0.90, normal_strength=0.8)
    mat_char = make_gltf_pbr_material("M_Sandbag_Scorch", None, None, 0.97, fallback_rgb=(0.06, 0.055, 0.05))

    rng = random.Random(840 + stage * 71)
    parts: list[bpy.types.Object] = []

    if stage == 0:
        # Pure authentic stacked sandbag emplacement (NO wooden beam on top — soldiers rest rifles directly on top bags!):
        # Front parapet wall (7 irregular draped courses -> ~1.05-1.14 m tall, battered slightly inward)
        _lay_organic_course_wall(
            parts, rng, burlap_mats,
            y_min=-2.20, y_max=2.20,
            base_x=0.30, num_courses=7, batter_per_course=-0.022,
            prefix="Front", seed_base=1000, firing_dips=True,
        )
        # Rear backing sandbag course (5 irregular courses behind the front wall for real bunker thickness & zero holes)
        _lay_organic_course_wall(
            parts, rng, burlap_mats,
            y_min=-2.05, y_max=2.05,
            base_x=-0.08, num_courses=5, batter_per_course=0.015,
            prefix="Back", seed_base=3000, firing_dips=False,
        )
        # Angled flank return wings wrapping back toward -X (defender bay), organically stacked 6 courses high
        for side_idx, side in enumerate((-1.0, 1.0)):
            wing_h = np.zeros(4, dtype=np.float32)
            for c in range(6):
                count = 3 if c < 4 else 2
                for w in range(count):
                    bag_len = rng.uniform(0.46, 0.62)
                    bag_h = rng.uniform(0.145, 0.180)
                    wx = 0.06 - w * 0.44 - (0.14 if (c % 2 == 1) else 0.0) + rng.uniform(-0.04, 0.04)
                    wy = side * (2.22 + w * 0.16) + rng.uniform(-0.03, 0.03)
                    wz = float(wing_h[w]) + bag_h * 0.46 - (0.016 if c > 0 else 0.0)
                    mat = burlap_mats[rng.choices([0, 1, 2], weights=[0.48, 0.30, 0.22])[0]]
                    parts.append(create_organic_sandbag(
                        f"Wing_{side_idx}_C{c}_{w}",
                        Vector((wx, wy, wz)),
                        Euler((rng.uniform(-0.05, 0.05), rng.uniform(-0.05, 0.05), side * math.radians(24.0) + rng.uniform(-0.12, 0.12))),
                        Vector((bag_len, rng.uniform(0.35, 0.42), bag_h)),
                        mat,
                        5000 + side_idx * 500 + c * 31 + w * 7,
                        drape_arch=rng.uniform(-0.035, 0.035),
                        slope_z=rng.uniform(-0.04, 0.04),
                        asym_fill=rng.uniform(-0.18, 0.18),
                    ))
                    wing_h[w] = wz + bag_h * 0.44

    elif stage == 1:
        # Stage 1: Breached sandbag wall (left and right flanks partially intact, center blown open & scattered)
        bpy.ops.mesh.primitive_cylinder_add(vertices=24, radius=1.55, depth=0.02, location=(0.0, 0.0, 0.01))
        scorch = bpy.context.active_object
        scorch.scale = (0.95, 1.25, 1.0)
        scorch.data.materials.append(mat_char)
        parts.append(scorch)
        _lay_organic_course_wall(
            parts, rng, burlap_mats,
            y_min=-2.15, y_max=-0.55,
            base_x=0.24, num_courses=4, batter_per_course=-0.02,
            prefix="DmgL", seed_base=7000,
        )
        _lay_organic_course_wall(
            parts, rng, burlap_mats,
            y_min=0.55, y_max=2.15,
            base_x=0.24, num_courses=3, batter_per_course=-0.02,
            prefix="DmgR", seed_base=7500,
        )
        for i in range(6):
            parts.append(create_organic_sandbag(
                f"DmgSpill_{i}",
                Vector((rng.uniform(-0.45, 0.55), rng.uniform(-0.85, 0.85), 0.09 + (i % 2) * 0.07)),
                Euler((rng.uniform(-0.22, 0.22), rng.uniform(-0.22, 0.22), rng.uniform(-1.1, 1.1))),
                Vector((rng.uniform(0.35, 0.44), rng.uniform(0.48, 0.66), rng.uniform(0.13, 0.17))),
                burlap_mats[i % 3], 7900 + i, drape_arch=rng.uniform(-0.04, 0.04),
            ))

    else:
        # Stage 2: Destroyed collapsed scatter of sandbags & scorched blast mark
        bpy.ops.mesh.primitive_cylinder_add(vertices=24, radius=1.95, depth=0.02, location=(0.0, 0.0, 0.01))
        scorch = bpy.context.active_object
        scorch.scale = (0.85, 1.35, 1.0)
        scorch.data.materials.append(mat_char)
        parts.append(scorch)
        for i in range(14):
            parts.append(create_organic_sandbag(
                f"RubbleBag_{i}",
                Vector((rng.uniform(-0.60, 0.60), rng.uniform(-2.1, 2.1), 0.08 + (i % 2) * 0.06)),
                Euler((rng.uniform(-0.25, 0.25), rng.uniform(-0.25, 0.25), rng.uniform(-1.2, 1.2))),
                Vector((rng.uniform(0.35, 0.44), rng.uniform(0.45, 0.65), rng.uniform(0.12, 0.16))),
                burlap_mats[i % 3], 9200 + i, drape_arch=rng.uniform(-0.04, 0.04),
            ))
        bpy.ops.mesh.primitive_cube_add(size=1.0, location=(0.18, -0.55, 0.10))
        beam = bpy.context.active_object
        beam.scale = (0.14, 1.35, 0.07)
        beam.rotation_euler = Euler((0.06, 0.58, 0.10))
        beam.data.materials.append(mat_wood)
        parts.append(beam)

    bpy.ops.object.select_all(action="DESELECT")
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    joined = bpy.context.active_object
    joined.name = {0: "SM_SandbagEmplacement", 1: "SM_SandbagDamaged", 2: "SM_SandbagDestroyed"}[stage]
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    # Snap bottom strictly to Z = 0
    min_z = min(v.co.z for v in joined.data.vertices)
    if abs(min_z) > 1e-4:
        for v in joined.data.vertices:
            v.co.z -= min_z

    return joined


def render_studio_preview(obj: bpy.types.Object, out_png: Path):
    """Render a Cycles studio 3/4 preview matching realistic daylight on the sandbag wall."""
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 28
    scene.render.resolution_x = 1024
    scene.render.resolution_y = 576
    scene.render.filepath = str(out_png)

    bpy.ops.mesh.primitive_plane_add(size=24.0, location=(0.0, 0.0, 0.0))
    ground = bpy.context.active_object
    gmat = bpy.data.materials.new("StudioGround")
    gmat.use_nodes = True
    gmat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.24, 0.21, 0.15, 1.0)
    gmat.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.96
    ground.data.materials.append(gmat)

    world = bpy.data.worlds.new("StudioWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes["Background"]
    bg.inputs["Color"].default_value = (0.55, 0.62, 0.72, 1.0)
    bg.inputs["Strength"].default_value = 0.75

    bpy.ops.object.light_add(type="SUN", location=(5.0, -4.0, 7.0))
    sun = bpy.context.active_object
    sun.data.energy = 4.2
    sun.rotation_euler = Euler((math.radians(48.0), math.radians(16.0), math.radians(42.0)))

    bpy.ops.object.camera_add(location=(3.6, -2.5, 1.75))
    cam = bpy.context.active_object
    direction = Vector((0.0, 0.0, 0.52)) - cam.location
    cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    cam.data.lens = 50.0
    scene.camera = cam

    bpy.ops.render.render(write_still=True)


def main():
    ASSETS.mkdir(parents=True, exist_ok=True)
    REVIEW.mkdir(parents=True, exist_ok=True)
    names = ("SM_SandbagEmplacement", "SM_SandbagDamaged", "SM_SandbagDestroyed")
    for stage, name in enumerate(names):
        obj = build_sandbag_variant(stage)
        out_glb = ASSETS / f"{name}.glb"
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.ops.export_scene.gltf(
            filepath=str(out_glb),
            export_format="GLB",
            use_selection=True,
            export_yup=True,
            export_apply=True,
            export_image_format="AUTO",
        )
        tris = sum(max(1, len(p.vertices) - 2) for p in obj.data.polygons)
        print(f"EXPORTED {out_glb.name}: {tris} tris, {out_glb.stat().st_size} bytes")
        if stage == 0:
            render_studio_preview(obj, REVIEW / "sandbag_emplacement_review_v2.png")
            print(f"RENDERED {REVIEW / 'sandbag_emplacement_review_v2.png'}")


if __name__ == "__main__":
    main()
