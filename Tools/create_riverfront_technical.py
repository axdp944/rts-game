"""Generate Revision 2 high-detail modular Toyota Hilux / Pickup Technical meshes for Modern Combat RTS.

Reference: ReferenceArchive/Riverfront/Technical/references/01-toyota-pickup-technical-reference.jpg
  - 1980s desert-worn Toyota pickup technical: warm sandy beige upper body, dusty brown lower fender wrap
    and diagonal retro side stripes, sculpted curved fenders & bed sides with true circular wheel-arch
    cutouts tightly framing chunky off-road tires, raked windshield with wipers, classic slatted TOYOTA
    grille with chrome bumper & round headlights, wing mirrors, A-frame bed DShK mount, and visible
    articulated suspension shocks/struts.

Run with the project's pre-installed Blender Python interpreter:
  Intermediate\\ApacheArtPython\\Scripts\\python.exe Tools\\create_riverfront_technical.py

Canonical vehicle coordinates (matching ARiverfrontUnit):
  - Metres, Z-up, +X = front (grille/bumper), +Y = right (passenger), -Y = left (driver).
  - Exact ground contact Z = 0.0 when 4 off-road wheels (radius = 0.41 m) sit at hubs:
      FL (+1.46, -0.76, 0.41), FR (+1.46, +0.76, 0.41)
      RL (-1.36, -0.76, 0.41), RR (-1.36, +0.76, 0.41)

Exports 10 modular GLBs to SourceAssets/Riverfront/Technical/:
  1. SM_Technical_Body.glb         - Sculpted beige/brown two-tone cab, fenders w/ circular wheel arches, bed, interior & A-frame DShK mount
  2. SM_Technical_Hood.glb         - Crowned sculpted hood (origin at rear hinge X=1.00, Y=0, Z=1.12)
  3. SM_Technical_DoorL.glb        - Sculpted left driver door + stalk mirror + handle (origin X=0.98, Y=-0.88, Z=0.78)
  4. SM_Technical_DoorR.glb        - Sculpted right passenger door + stalk mirror + handle (origin X=0.98, Y=+0.88, Z=0.78)
  5. SM_Technical_Tailgate.glb     - Stamped rear tailgate w/ latch (origin at bottom hinge X=-2.42, Y=0, Z=0.58)
  6. SM_Technical_GlassIntact.glb  - Raked windshield, rear & vent glass (origin 0,0,0; translucent UE Glass assigned in C++)
  7. SM_Technical_GlassBroken.glb  - Jagged shattered safety-glass shards around window frames (origin 0,0,0)
  8. SM_Technical_Wheel.glb        - High-res sculpted off-road tire (R=0.41 m, 3D tread lugs) + 6-lug deep-dish rim (origin 0,0,0)
  9. SM_Technical_Strut.glb        - Articulated hydraulic shock/coil strut unit (origin at top mount 0,0,0; extends down -Z 0.42 m)
 10. SM_Technical_ChassisWreck.glb - Scorched blown-apart pickup skeleton matching Revision 2 silhouette
"""

import math
from pathlib import Path

import bpy
import bmesh
import numpy as np
from mathutils import Matrix, Vector
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "SourceAssets/Riverfront/Technical"
TEX_DIR = ASSETS / "Textures"
REVIEW = ROOT / "ReferenceArchive/Riverfront/Technical/studio-reviews"

PARTS: list[bpy.types.Object] = []

# Canonical vehicle geometry constants (metres)
FRONT_AXLE_X = 1.46
REAR_AXLE_X = -1.36
WHEEL_TRACK_Y = 0.76
WHEEL_RADIUS = 0.41
WHEEL_WIDTH = 0.27
ARCH_RADIUS = 0.505  # Clean ~9.5 cm suspension clearance above 0.41 m off-road tire!


# =============================================================================
# Procedural High-Res Desert Technical Textures (1024x1024)
# =============================================================================

def _tile_noise(size: int, freq: int, seed: int) -> np.ndarray:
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
    Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), mode="RGBA").save(path)
    return path


def generate_textures() -> dict[str, Path]:
    TEX_DIR.mkdir(parents=True, exist_ok=True)
    paths: dict[str, Path] = {}
    sz = 1024

    # 1. Side-projected 1980s Toyota Desert Technical Paint (U maps X in [-2.55, +2.55], V maps Z in [0.30, 1.85])
    #    Warm sandy desert beige upper + rich dusty brown front fender flare/lower rocker + retro diagonal stripes!
    u = np.linspace(0.0, 1.0, sz, dtype=np.float32)[None, :]  # 0 = rear (-2.55m), 1 = front (+2.55m)
    v = np.linspace(1.0, 0.0, sz, dtype=np.float32)[:, None]  # image row 0 = top (V=1 -> Z=1.85m), row sz-1 = bottom (Z=0.30m)
    wx = -2.55 + u * 5.10
    wz = 0.30 + v * 1.55

    n_paint = _fbm(sz, (6, 14, 32, 64), (0.42, 0.28, 0.18, 0.12), 1101)
    n_dust = _fbm(sz, (8, 20, 44, 88), (0.40, 0.30, 0.18, 0.12), 1102)
    n_chip = _fbm(sz, (16, 40, 96), (0.45, 0.35, 0.20), 1103)

    # Base sun-baked sandy desert beige (#D3BF9B)
    beige_lo = np.array([192.0, 173.0, 140.0], dtype=np.float32)
    beige_hi = np.array([220.0, 203.0, 171.0], dtype=np.float32)
    rgb = beige_lo + (beige_hi - beige_lo) * n_paint[..., None]

    # Classic 1980s earthy saddle brown (#6B4830) wrapping front fender, lower rocker & rear wheel arch
    brown_c = np.array([104.0, 71.0, 48.0], dtype=np.float32) + np.array([22.0, 16.0, 12.0], dtype=np.float32) * n_paint[..., None]
    ochre_c = np.array([164.0, 118.0, 68.0], dtype=np.float32)

    # Front fender brown wrap (X > +0.86, Z < 0.96, curving cleanly down around front wheel arch & lower rocker)
    lower_rocker = (wz < 0.62)
    front_fender_wrap = (wx > 0.88) & (wz < (0.94 - np.clip(wx - 1.60, 0.0, 1.0) * 0.10))
    # Sweeping retro diagonal stripe across door (X in [0.15, 0.88]) rising cleanly into the horizontal bed stripe!
    diag_band = (wx >= 0.18) & (wx <= 0.90) & (wz >= 0.62) & (wz <= 0.93)
    diag_coord = (wx - 0.18) * 0.45 + (wz - 0.62)
    diag_stripe1 = diag_band & (diag_coord > 0.16) & (diag_coord < 0.30)
    diag_stripe2 = diag_band & (diag_coord > 0.33) & (diag_coord < 0.41)
    # Horizontal twin accent stripes running from door through entire pickup bed side (Z = 0.84..0.93)
    bed_stripe_hi = (wx < 0.92) & (wz >= 0.875) & (wz <= 0.935)
    bed_stripe_lo = (wx < 0.92) & (wz >= 0.825) & (wz <= 0.860)

    # Apply brown two-tone & ochre retro graphics
    brown_mask = (lower_rocker | front_fender_wrap | diag_stripe1 | bed_stripe_hi).astype(np.float32)
    ochre_mask = (diag_stripe2 | bed_stripe_lo).astype(np.float32)
    rgb = rgb * (1.0 - brown_mask[..., None]) + brown_c * brown_mask[..., None]
    rgb = rgb * (1.0 - ochre_mask[..., None]) + ochre_c * ochre_mask[..., None]

    # Heavy desert dust & mud splatter concentrated along lower rockers & around both wheel wells!
    dist_fw = np.sqrt((wx - FRONT_AXLE_X) ** 2 + (wz - 0.41) ** 2)
    dist_rw = np.sqrt((wx - REAR_AXLE_X) ** 2 + (wz - 0.41) ** 2)
    wheel_spray = np.clip((0.76 - np.minimum(dist_fw, dist_rw)) * 1.45, 0.0, 0.65)
    low_dust = np.clip((0.86 - wz) * 1.15, 0.0, 0.62)
    dust_amt = np.clip((low_dust + wheel_spray) * (0.45 + 0.85 * n_dust) + (n_dust - 0.56) * 0.65, 0.0, 0.72)
    dust_c = np.array([154.0, 134.0, 102.0], dtype=np.float32)
    rgb = rgb * (1.0 - dust_amt[..., None]) + dust_c * dust_amt[..., None]

    # Fine sun-baked wear chips & minor edge rust
    chip_amt = np.clip((n_chip - 0.81) * 5.2, 0.0, 0.55)
    rgb = rgb * (1.0 - chip_amt[..., None]) + np.array([98.0, 58.0, 36.0], dtype=np.float32) * chip_amt[..., None]
    paths["side_livery"] = _save_rgba(TEX_DIR / "T_Technical_DesertLivery.png",
                                      np.concatenate([rgb, np.full((sz, sz, 1), 255.0)], axis=-1))

    # 2. Sun-baked sandy beige top/hood/roof paint (dust-streaked matching upper body!)
    nt = _fbm(sz, (6, 14, 30, 60), (0.44, 0.30, 0.16, 0.10), 1201)
    nd = _fbm(sz, (8, 22, 48), (0.46, 0.34, 0.20), 1202)
    rgb_top = beige_lo + (beige_hi - beige_lo) * nt[..., None]
    d_top = np.clip((nd - 0.46) * 1.25, 0.0, 0.46)
    rgb_top = rgb_top * (1.0 - d_top[..., None]) + dust_c * d_top[..., None]
    paths["beige_top"] = _save_rgba(TEX_DIR / "T_Technical_BeigePaint.png",
                                    np.concatenate([rgb_top, np.full((sz, sz, 1), 255.0)], axis=-1))

    # 3. Dusty off-road tire rubber with desert silt in tread crevices
    n_tire = _fbm(512, (8, 16, 36, 72), (0.36, 0.30, 0.20, 0.14), 3001)
    rgb_t = np.array([34.0, 33.0, 31.0], dtype=np.float32) + np.array([58.0, 50.0, 38.0], dtype=np.float32) * n_tire[..., None]
    paths["tire"] = _save_rgba(TEX_DIR / "T_Technical_Tire.png",
                               np.concatenate([rgb_t, np.full((512, 512, 1), 255.0)], axis=-1))

    # 4. Weathered gunmetal / welded steel pedestal, axles & chassis
    n_st = _fbm(512, (6, 14, 28, 56), (0.40, 0.30, 0.18, 0.12), 4001)
    rgb_s = np.array([42.0, 43.0, 44.0], dtype=np.float32) + np.array([38.0, 34.0, 28.0], dtype=np.float32) * n_st[..., None]
    paths["steel"] = _save_rgba(TEX_DIR / "T_Technical_Steel.png",
                                np.concatenate([rgb_s, np.full((512, 512, 1), 255.0)], axis=-1))

    # 5. Dusty weathered steel rim (muted warm grey with desert brake dust)
    n_rim = _fbm(512, (6, 16, 32), (0.45, 0.35, 0.20), 4201)
    rgb_r = np.array([118.0, 112.0, 100.0], dtype=np.float32) + np.array([48.0, 44.0, 36.0], dtype=np.float32) * n_rim[..., None]
    paths["rim"] = _save_rgba(TEX_DIR / "T_Technical_Rim.png",
                              np.concatenate([rgb_r, np.full((512, 512, 1), 255.0)], axis=-1))

    # 6. Scratched olive ammo crate / jerrycan
    n_cr = _fbm(512, (6, 16, 32), (0.45, 0.35, 0.20), 5001)
    rgb_c = np.array([66.0, 74.0, 46.0], dtype=np.float32) + np.array([30.0, 32.0, 22.0], dtype=np.float32) * n_cr[..., None]
    paths["crate"] = _save_rgba(TEX_DIR / "T_Technical_AmmoCrate.png",
                                np.concatenate([rgb_c, np.full((512, 512, 1), 255.0)], axis=-1))

    # 7. Scorched blown-apart wreck texture (heavy soot + heat-blistered rust over beige)
    nw = _fbm(512, (6, 12, 24, 48), (0.42, 0.30, 0.18, 0.10), 2001)
    nr = _fbm(512, (8, 18, 36, 64), (0.36, 0.32, 0.20, 0.12), 2002)
    ns = _fbm(512, (5, 12, 26, 52), (0.44, 0.32, 0.16, 0.08), 2003)
    rgb_w = np.array([98.0, 86.0, 68.0], dtype=np.float32) + np.array([48.0, 42.0, 32.0], dtype=np.float32) * nw[..., None]
    rust_m = np.clip((nr - 0.45) * 3.0, 0.0, 0.85)
    rgb_w = rgb_w * (1.0 - rust_m[..., None]) + np.array([96.0, 44.0, 22.0], dtype=np.float32) * rust_m[..., None]
    soot_m = np.clip((ns - 0.34) * 2.6, 0.0, 0.90)
    rgb_w = rgb_w * (1.0 - soot_m[..., None]) + np.array([20.0, 19.0, 18.0], dtype=np.float32) * soot_m[..., None]
    paths["wreck_char"] = _save_rgba(TEX_DIR / "T_Technical_ScorchedWreck.png",
                                     np.concatenate([rgb_w, np.full((512, 512, 1), 255.0)], axis=-1))

    # 8. Crisp "TOYOTA" grille badge texture (black plate + bright brushed silver letters)
    badge = Image.new("RGBA", (512, 128), (18, 18, 18, 255))
    draw = ImageDraw.Draw(badge)
    try:
        font = ImageFont.truetype("arialbd.ttf", 84)
    except Exception:
        font = ImageFont.load_default()
    draw.rectangle([4, 4, 507, 123], outline=(165, 165, 160, 255), width=4)
    bbox = draw.textbbox((0, 0), "TOYOTA", font=font)
    tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
    draw.text(((512 - tw) // 2, (128 - th) // 2 - bbox[1]), "TOYOTA", fill=(232, 232, 226, 255), font=font)
    badge_path = TEX_DIR / "T_Technical_ToyotaBadge.png"
    badge.save(badge_path)
    paths["badge"] = badge_path

    return paths


# =============================================================================
# Blender Mesh & Sculpting Helpers
# =============================================================================

def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    PARTS.clear()


def make_mat(name: str, color, metal=0.1, rough=0.65, tex_path: Path | None = None):
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Base Color"].default_value = (*color, 1.0)
    bsdf.inputs["Metallic"].default_value = metal
    bsdf.inputs["Roughness"].default_value = rough
    if tex_path is not None:
        img = bpy.data.images.load(str(tex_path), check_existing=True)
        try:
            img.pack()
        except Exception:
            pass
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = img
        nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def _apply_side_livery_uvs(me: bpy.types.Mesh):
    """Map world (X, Z) directly onto the 1024x1024 side livery texture so graphics align across fenders, doors & bed!"""
    uv = me.uv_layers.get("UVMap") or me.uv_layers.new(name="UVMap")
    for poly in me.polygons:
        for li in poly.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            u = max(0.0, min(1.0, (co.x + 2.55) / 5.10))
            v = max(0.0, min(1.0, (co.z - 0.30) / 1.55))
            uv.data[li].uv = (u, v)


def _apply_box_uvs(me: bpy.types.Mesh, tile=0.6):
    uv = me.uv_layers.get("UVMap") or me.uv_layers.new(name="UVMap")
    for poly in me.polygons:
        n = poly.normal
        ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
        for li in poly.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            if az >= ax and az >= ay:
                u, v = co.x * tile, co.y * tile
            elif ax >= ay:
                u, v = co.y * tile, co.z * tile
            else:
                u, v = co.x * tile, co.z * tile
            uv.data[li].uv = (u, v)


def _finish_bmesh_obj(name: str, bm: bmesh.types.BMesh, mat, smooth=True, livery_uv=False, tile=0.6):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    if smooth:
        for p in me.polygons:
            p.use_smooth = True
    me.materials.append(mat)
    if livery_uv:
        _apply_side_livery_uvs(me)
    else:
        _apply_box_uvs(me, tile=tile)
    obj = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(obj)
    PARTS.append(obj)
    return obj


def body_half_width(z: float) -> float:
    """Authentic 1980s Toyota pickup cross-section half-width Y(z) — subtle belly crown, tucked rocker & cab tumblehome!"""
    if z < 0.56:
        # Tucked lower rocker sill curving neatly inward underneath
        t = max(0.0, min(1.0, (z - 0.38) / 0.18))
        return 0.79 + 0.105 * math.sin(t * math.pi * 0.5)
    elif z < 0.94:
        # Subtle outward mid-panel crown peaking near Z=0.80 (max 0.905 m)
        t = (z - 0.56) / 0.38
        return 0.895 + 0.012 * math.sin(t * math.pi)
    elif z <= 1.15:
        # Slight upper shoulder tumblehome inward toward hood/bed top rail
        t = (z - 0.94) / 0.21
        return 0.895 - 0.032 * t
    else:
        # Cab greenhouse tumblehome tapering smoothly inward to roof (0.745 m half-width at Z=1.72)
        t = min(1.0, (z - 1.15) / 0.58)
        return 0.863 - 0.118 * t


def add_sculpted_side_panel_with_arch(
    name: str,
    side_sign: float,
    x_rear: float,
    x_front: float,
    z_bot: float,
    z_top: float,
    arch_cx: float,
    arch_cz: float,
    arch_r: float,
    thickness: float,
    mat,
    livery_uv=True,
    front_drop: float = 0.0,
):
    """Build a smooth automotive body side panel (fender or bed quarter) with a true 24-segment circular wheel-arch cutout!"""
    bm = bmesh.new()

    # Build ordered 2D boundary in (x, z) tracing counter-clockwise:
    # bottom-rear -> arch rear lip -> 24-step circular arch -> arch front lip -> bottom-front -> top-front -> top-rear
    # Clamp arch endpoints where the circle crosses z_bot
    dz = z_bot - arch_cz
    dx_cut = math.sqrt(max(0.01, arch_r * arch_r - dz * dz))
    x_a_rear = max(x_rear + 0.06, arch_cx - dx_cut)
    x_a_front = min(x_front - 0.06, arch_cx + dx_cut)

    ang_rear = math.atan2(z_bot - arch_cz, x_a_rear - arch_cx)
    ang_front = math.atan2(z_bot - arch_cz, x_a_front - arch_cx)
    if ang_rear < ang_front:
        ang_rear += 2.0 * math.pi

    # Build vertical stations along X from x_rear to x_front, computing z_low(x) (arch cutout!) and z_high(x)
    # Use dense stations around the wheel arch so the cutout is a razor-clean circular curve!
    xs = []
    # Rear section before arch
    for i in range(6):
        xs.append(x_rear + (x_a_rear - x_rear) * (i / 6.0))
    # 24 stations along the circular wheel arch from rear lip to front lip
    arch_steps = 24
    for i in range(arch_steps + 1):
        a = ang_rear + (ang_front - ang_rear) * (i / arch_steps)
        xs.append(arch_cx + math.cos(a) * arch_r)
    # Front section after arch
    for i in range(1, 7):
        xs.append(x_a_front + (x_front - x_a_front) * (i / 6.0))

    # For each X station, build 5 vertical profile rings from z_low(x) to z_high(x)
    # so the panel has real vertical curvature (tucked rocker, belly crown, shoulder crease, rolled top lip)!
    nz = 6
    outer_grid = []
    inner_grid = []

    for x in xs:
        dist_ax = abs(x - arch_cx)
        if dist_ax < arch_r - 1e-4:
            z_lo = max(z_bot, arch_cz + math.sqrt(max(0.0, arch_r * arch_r - dist_ax * dist_ax)))
        else:
            z_lo = z_bot
        # Gentle nose downward taper for front fender
        u_f = max(0.0, min(1.0, (x - x_rear) / max(1e-4, x_front - x_rear)))
        z_hi = z_top - front_drop * (u_f * u_f)
        if z_hi < z_lo + 0.06:
            z_hi = z_lo + 0.06

        # Subtle longitudinal nose taper near very front of truck (X > 2.05 m)
        nose_taper = 0.0
        if x > 2.00:
            nt = min(1.0, (x - 2.00) / 0.44)
            nose_taper = 0.042 * (nt * nt)

        # Subtle flared lip right along the circular wheel-arch rim!
        col_out = []
        col_in = []
        for iz in range(nz):
            fz = iz / (nz - 1)
            z = z_lo + (z_hi - z_lo) * fz
            # Subtle raised flare around the wheel arch edge
            d_arch = math.hypot(x - arch_cx, z - arch_cz)
            flare = 0.0
            if arch_r - 0.01 <= d_arch <= arch_r + 0.095 and z >= arch_cz - 0.05:
                ft = 1.0 - max(0.0, d_arch - arch_r) / 0.095
                flare = 0.028 * (ft * ft)
            # Crisp recessed character groove right at Z = 0.91 m
            crease = -0.008 * math.exp(-((z - 0.91) / 0.024) ** 2)
            y_out = (body_half_width(z) - nose_taper + flare + crease) * side_sign
            y_in = (body_half_width(z) - nose_taper - thickness) * side_sign
            col_out.append(bm.verts.new((x, y_out, z)))
            col_in.append(bm.verts.new((x, y_in, z)))
        outer_grid.append(col_out)
        inner_grid.append(col_in)

    nx = len(xs)
    for ix in range(nx - 1):
        for iz in range(nz - 1):
            # Outer skin
            if side_sign > 0:
                bm.faces.new((outer_grid[ix][iz], outer_grid[ix + 1][iz], outer_grid[ix + 1][iz + 1], outer_grid[ix][iz + 1]))
                bm.faces.new((inner_grid[ix][iz], inner_grid[ix][iz + 1], inner_grid[ix + 1][iz + 1], inner_grid[ix + 1][iz]))
            else:
                bm.faces.new((outer_grid[ix][iz], outer_grid[ix][iz + 1], outer_grid[ix + 1][iz + 1], outer_grid[ix + 1][iz]))
                bm.faces.new((inner_grid[ix][iz], inner_grid[ix + 1][iz], inner_grid[ix + 1][iz + 1], inner_grid[ix][iz + 1]))
        # Stitch top rim & bottom/arch rim cleanly!
        bm.faces.new((outer_grid[ix][nz - 1], outer_grid[ix + 1][nz - 1], inner_grid[ix + 1][nz - 1], inner_grid[ix][nz - 1]))
        bm.faces.new((inner_grid[ix][0], inner_grid[ix + 1][0], outer_grid[ix + 1][0], outer_grid[ix][0]))

    # Cap front & rear vertical edges
    for iz in range(nz - 1):
        bm.faces.new((inner_grid[0][iz], outer_grid[0][iz], outer_grid[0][iz + 1], inner_grid[0][iz + 1]))
        bm.faces.new((outer_grid[-1][iz], inner_grid[-1][iz], inner_grid[-1][iz + 1], outer_grid[-1][iz + 1]))

    return _finish_bmesh_obj(name, bm, mat, smooth=True, livery_uv=livery_uv)


def add_wheel_well_liner(name: str, side_sign: float, arch_cx: float, arch_cz: float, arch_r: float, depth: float, mat):
    """Curved dark steel inner wheel-well tub tucked cleanly behind each circular wheel arch."""
    bm = bmesh.new()
    steps = 20
    y_out = 0.84 * side_sign
    y_in = (0.84 - depth) * side_sign
    ring_out = []
    ring_in = []
    for i in range(steps + 1):
        a = math.radians(-8.0 + 196.0 * (i / steps))
        px = arch_cx + math.cos(a) * (arch_r - 0.01)
        pz = arch_cz + math.sin(a) * (arch_r - 0.01)
        ring_out.append(bm.verts.new((px, y_out, pz)))
        ring_in.append(bm.verts.new((px, y_in, pz)))
    for i in range(steps):
        bm.faces.new((ring_out[i], ring_out[i + 1], ring_in[i + 1], ring_in[i]))
    # Inner vertical splash wall blocking see-through across the frame
    center_in = bm.verts.new((arch_cx, y_in, arch_cz + 0.05))
    for i in range(steps):
        bm.faces.new((ring_in[i], ring_in[i + 1], center_in))
    return _finish_bmesh_obj(name, bm, mat, smooth=True, livery_uv=False)


def add_box(name, loc, size, mat, rot=(0.0, 0.0, 0.0), bevel=0.012, tile=0.5, livery_uv=False, smooth=False):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=loc, rotation=rot)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if bevel > 0.0:
        mod = obj.modifiers.new("Bevel", "BEVEL")
        mod.width = bevel
        mod.segments = 2
        bpy.ops.object.modifier_apply(modifier="Bevel")
    if smooth:
        for p in obj.data.polygons:
            p.use_smooth = True
    obj.data.materials.append(mat)
    if livery_uv:
        _apply_side_livery_uvs(obj.data)
    else:
        _apply_box_uvs(obj.data, tile=tile)
    PARTS.append(obj)
    return obj


def add_cyl(name, p0, p1, radius, mat, sides=16, smooth=True, tile=0.6):
    v0, v1 = Vector(p0), Vector(p1)
    delta = v1 - v0
    length = delta.length
    if length < 1e-5:
        return None
    mid = (v0 + v1) * 0.5
    quat = Vector((0, 0, 1)).rotation_difference(delta.normalized())
    bpy.ops.mesh.primitive_cylinder_add(vertices=sides, radius=radius, depth=length, location=mid)
    obj = bpy.context.active_object
    obj.name = name
    obj.rotation_euler = quat.to_euler()
    if smooth:
        for p in obj.data.polygons:
            p.use_smooth = True
    obj.data.materials.append(mat)
    _apply_box_uvs(obj.data, tile=tile)
    PARTS.append(obj)
    return obj


def shift_all_parts(offset):
    off = Vector(offset)
    for o in PARTS:
        o.location = o.location + off
    bpy.context.view_layer.update()


def join_and_export_glb(name: str, out_dir: Path) -> Path:
    out_dir.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    valid = [o for o in PARTS if o is not None and o.type == "MESH"]
    for o in valid:
        o.select_set(True)
    bpy.context.view_layer.objects.active = valid[0]
    if len(valid) > 1:
        bpy.ops.object.join()
    merged = bpy.context.active_object
    merged.name = name
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    glb_path = out_dir / f"{name}.glb"
    bpy.ops.export_scene.gltf(
        filepath=str(glb_path),
        export_format="GLB",
        use_selection=True,
        export_apply=True,
        export_normals=True,
        export_texcoords=True,
        export_materials="EXPORT",
    )
    tris = sum(max(0, len(p.vertices) - 2) for p in merged.data.polygons)
    print(f"EXPORTED {glb_path.name}: {tris} tris")
    return glb_path


def make_palette(tex: dict[str, Path]):
    return {
        "livery": make_mat("M_Tech_DesertLivery", (0.82, 0.75, 0.61), metal=0.10, rough=0.58, tex_path=tex["side_livery"]),
        "beige": make_mat("M_Tech_BeigePaint", (0.82, 0.75, 0.61), metal=0.10, rough=0.56, tex_path=tex["beige_top"]),
        "brown": make_mat("M_Tech_BrownTrim", (0.38, 0.25, 0.17), metal=0.08, rough=0.62),
        "trim": make_mat("M_Tech_TrimBlack", (0.09, 0.09, 0.09), metal=0.12, rough=0.72),
        "steel": make_mat("M_Tech_Steel", (0.24, 0.25, 0.26), metal=0.68, rough=0.50, tex_path=tex["steel"]),
        "chrome": make_mat("M_Tech_Chrome", (0.76, 0.77, 0.78), metal=0.90, rough=0.18),
        "headlight": make_mat("M_Tech_Headlight", (0.92, 0.91, 0.85), metal=0.08, rough=0.10),
        "taillight": make_mat("M_Tech_Taillight", (0.68, 0.08, 0.05), metal=0.08, rough=0.22),
        "amber": make_mat("M_Tech_Amber", (0.86, 0.42, 0.04), metal=0.08, rough=0.22),
        "interior": make_mat("M_Tech_Interior", (0.14, 0.13, 0.12), metal=0.04, rough=0.86),
        "seat": make_mat("M_Tech_Seat", (0.30, 0.24, 0.18), metal=0.0, rough=0.90),
        "crate": make_mat("M_Tech_AmmoCrate", (0.28, 0.31, 0.20), metal=0.12, rough=0.78, tex_path=tex["crate"]),
        "tire": make_mat("M_Tech_Tire", (0.12, 0.11, 0.10), metal=0.0, rough=0.86, tex_path=tex["tire"]),
        "rim": make_mat("M_Tech_Rim", (0.50, 0.48, 0.43), metal=0.58, rough=0.46, tex_path=tex["rim"]),
        "shock": make_mat("M_Tech_ShockYellow", (0.72, 0.56, 0.14), metal=0.35, rough=0.42),
        "badge": make_mat("M_Tech_ToyotaBadge", (0.85, 0.85, 0.82), metal=0.45, rough=0.32, tex_path=tex["badge"]),
        "glass": make_mat("M_Tech_Glass", (0.14, 0.20, 0.22), metal=0.18, rough=0.08),
        "shard": make_mat("M_Tech_BrokenGlass", (0.78, 0.83, 0.85), metal=0.10, rough=0.22),
        "wreck": make_mat("M_Tech_WreckChar", (0.16, 0.15, 0.14), metal=0.32, rough=0.88, tex_path=tex["wreck_char"]),
        "rust": make_mat("M_Tech_Rust", (0.24, 0.17, 0.14), metal=0.38, rough=0.86, tex_path=tex["wreck_char"]),
    }


# =============================================================================
# 1. SM_Technical_Body (Sculpted 1980s Toyota Hilux / Pickup + Circular Wheel Arches)
# =============================================================================

def build_body(m: dict):
    # --- Ladder Chassis Rails, Leaf Springs & Undercarriage ---
    for sy in (-0.38, 0.38):
        add_box(f"FrameRail_{sy:+.0f}", (0.04, sy, 0.44), (4.68, 0.085, 0.12), m["steel"], bevel=0.008)
        # Rear multi-leaf spring pack visibly arcing over rear wheel arch frame mount!
        for li in range(3):
            add_box(f"LeafSpring_{sy:+.0f}_{li}", (REAR_AXLE_X, sy * 1.32, 0.46 - li * 0.018),
                    (1.04 - li * 0.18, 0.065, 0.016), m["steel"], bevel=0.003)
        # Front upper shock towers
        add_cyl(f"FrontShockTower_{sy:+.0f}", (FRONT_AXLE_X, sy * 1.48, 0.54), (FRONT_AXLE_X, sy * 1.38, 0.82), 0.048, m["steel"], sides=12)
    for cx in (-2.20, -1.36, -0.35, 0.72, 1.46, 2.26):
        add_box(f"CrossMem_{cx:+.1f}", (cx, 0.0, 0.43), (0.09, 0.84, 0.09), m["steel"], bevel=0.006)
    # Center transfer case, driveshaft & exhaust muffler + tailpipe
    add_box("TransferCase", (0.35, 0.0, 0.40), (0.58, 0.34, 0.24), m["trim"], bevel=0.03)
    add_cyl("RearDriveshaft", (0.10, 0.0, 0.41), (REAR_AXLE_X + 0.15, 0.0, 0.41), 0.034, m["steel"], sides=12)
    add_cyl("FrontDriveshaft", (0.60, 0.10, 0.40), (FRONT_AXLE_X - 0.12, 0.10, 0.41), 0.028, m["steel"], sides=10)
    add_cyl("ExhaustPipe", (0.85, -0.26, 0.36), (-2.38, -0.36, 0.31), 0.026, m["steel"], sides=10)
    add_cyl("Muffler", (-0.65, -0.28, 0.36), (-1.18, -0.28, 0.36), 0.072, m["steel"], sides=14)
    # Fuel tank tucked under bed
    add_box("FuelTank", (-0.62, 0.18, 0.42), (0.82, 0.36, 0.22), m["trim"], bevel=0.03)

    # --- Sculpted Front Fenders with TRUE 24-Segment Circular Wheel-Arch Cutouts! ---
    for sy in (-1.0, 1.0):
        add_sculpted_side_panel_with_arch(
            f"FrontFender_{sy:+.0f}",
            side_sign=sy,
            x_rear=0.96,
            x_front=2.39,
            z_bot=0.45,
            z_top=1.13,
            arch_cx=FRONT_AXLE_X,
            arch_cz=WHEEL_RADIUS,
            arch_r=ARCH_RADIUS,
            thickness=0.09,
            mat=m["livery"],
            livery_uv=True,
            front_drop=0.055,
        )
        add_wheel_well_liner(f"FrontLiner_{sy:+.0f}", sy, FRONT_AXLE_X, WHEEL_RADIUS, ARCH_RADIUS, 0.34, m["trim"])
        # Dangling black rubber front mud flap just behind front wheel well (just like reference photo!)
        add_box(f"FrontMudFlap_{sy:+.0f}", (FRONT_AXLE_X - 0.51, sy * 0.77, 0.33), (0.022, 0.27, 0.26), m["trim"],
                rot=(0.0, math.radians(8.0), 0.0), bevel=0.004)
        # Side fender marker badge & vent trim behind front arch
        add_box(f"FenderBadge_{sy:+.0f}", (1.03, sy * 0.905, 0.84), (0.12, 0.015, 0.042), m["chrome"], bevel=0.003)

    # --- Sculpted Pickup Bed Side Panels with TRUE 24-Segment Circular Wheel-Arch Cutouts! ---
    for sy in (-1.0, 1.0):
        add_sculpted_side_panel_with_arch(
            f"BedSide_{sy:+.0f}",
            side_sign=sy,
            x_rear=-2.42,
            x_front=-0.22,
            z_bot=0.46,
            z_top=1.13,
            arch_cx=REAR_AXLE_X,
            arch_cz=WHEEL_RADIUS,
            arch_r=ARCH_RADIUS,
            thickness=0.10,
            mat=m["livery"],
            livery_uv=True,
            front_drop=0.0,
        )
        add_wheel_well_liner(f"RearLiner_{sy:+.0f}", sy, REAR_AXLE_X, WHEEL_RADIUS, ARCH_RADIUS, 0.34, m["trim"])
        # Rear black rubber mud flap
        add_box(f"RearMudFlap_{sy:+.0f}", (REAR_AXLE_X - 0.52, sy * 0.77, 0.33), (0.022, 0.27, 0.26), m["trim"],
                rot=(0.0, math.radians(10.0), 0.0), bevel=0.004)
        # Classic 1980s Hilux rolled top bed lip & external tie-down hooks (4 per side)
        add_box(f"BedTopLip_{sy:+.0f}", (-1.32, sy * 0.885, 1.135), (2.22, 0.085, 0.036), m["beige"], bevel=0.010, smooth=True)
        for hx in (-2.22, -1.68, -0.96, -0.44):
            add_cyl(f"TieHook_{sy:+.0f}_{hx:.1f}", (hx, sy * 0.925, 1.07), (hx, sy * 0.925, 1.115), 0.010, m["steel"], sides=8)
        # Inner wheel-house humps inside pickup bed
        add_box(f"InnerWheelHouse_{sy:+.0f}", (REAR_AXLE_X, sy * 0.67, 0.80), (0.86, 0.24, 0.25), m["beige"], bevel=0.03, smooth=True)

    # --- Engine Bay + Detailed Inline-4 Engine (Revealed when Hood Pops Ajar!) ---
    add_box("EngineFloor", (1.66, 0.0, 0.55), (1.18, 1.16, 0.06), m["trim"], bevel=0.008)
    add_box("RadiatorCore", (2.26, 0.0, 0.82), (0.09, 0.86, 0.44), m["steel"], bevel=0.01)
    add_box("EngineBlock", (1.66, 0.0, 0.78), (0.64, 0.36, 0.36), m["steel"], bevel=0.025)
    add_box("ValveCover", (1.66, 0.0, 0.99), (0.58, 0.24, 0.09), m["chrome"], bevel=0.02, smooth=True)
    add_cyl("AirCleaner", (1.56, 0.26, 0.96), (1.56, 0.26, 1.04), 0.14, m["trim"], sides=16)
    add_box("Battery", (2.00, -0.42, 0.82), (0.24, 0.18, 0.20), m["trim"], bevel=0.012)
    add_cyl("RadiatorHose", (2.22, 0.14, 0.96), (1.84, 0.10, 0.95), 0.026, m["trim"], sides=10)

    # --- Classic 1980s TOYOTA Front Grille, Twin Round Headlights, Amber Corners & Chrome Bumper! ---
    add_box("FrontCoreSupport", (2.35, 0.0, 0.80), (0.10, 1.62, 0.52), m["trim"], bevel=0.012)
    # Recessed black grille center + horizontal chrome-trimmed slats (just like photo!)
    add_box("GrilleBack", (2.39, 0.0, 0.84), (0.04, 0.92, 0.30), m["trim"], bevel=0.006)
    for gz in (0.73, 0.785, 0.84, 0.895, 0.95):
        add_box(f"GrilleSlat_{gz:.2f}", (2.415, 0.0, gz), (0.022, 0.90, 0.016), m["chrome"], bevel=0.003)
    # Chrome grille perimeter bezel
    add_box("GrilleFrameTop", (2.415, 0.0, 0.99), (0.032, 1.56, 0.026), m["chrome"], bevel=0.005)
    add_box("GrilleFrameBot", (2.415, 0.0, 0.69), (0.032, 1.56, 0.026), m["chrome"], bevel=0.005)
    # Crisp "TOYOTA" badge plate right in center of grille!
    bm_b = bmesh.new()
    bv0 = bm_b.verts.new((2.432, -0.19, 0.805))
    bv1 = bm_b.verts.new((2.432,  0.19, 0.805))
    bv2 = bm_b.verts.new((2.432,  0.19, 0.885))
    bv3 = bm_b.verts.new((2.432, -0.19, 0.885))
    bf = bm_b.faces.new((bv0, bv1, bv2, bv3))
    uv_lay = bm_b.loops.layers.uv.new("UVMap")
    uvs = [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]
    for lp, uv_c in zip(bf.loops, uvs):
        lp[uv_lay].uv = uv_c
    me_b = bpy.data.meshes.new("ToyotaBadge")
    bm_b.to_mesh(me_b)
    bm_b.free()
    me_b.materials.append(m["badge"])
    obj_b = bpy.data.objects.new("ToyotaBadge", me_b)
    bpy.context.collection.objects.link(obj_b)
    PARTS.append(obj_b)

    # Twin recessed round chrome headlights + outer amber marker/turn lamps (matching photo!)
    for sy in (-1.0, 1.0):
        # Black headlight bucket housing
        add_box(f"HeadlightBezel_{sy:+.0f}", (2.40, sy * 0.63, 0.84), (0.045, 0.34, 0.27), m["trim"], bevel=0.012)
        # Round chrome headlight ring + domed glass lens
        add_cyl(f"HeadlightRing_{sy:+.0f}", (2.412, sy * 0.57, 0.84), (2.432, sy * 0.57, 0.84), 0.095, m["chrome"], sides=20)
        add_cyl(f"HeadlightLens_{sy:+.0f}", (2.420, sy * 0.57, 0.84), (2.438, sy * 0.57, 0.84), 0.080, m["headlight"], sides=20)
        # Square amber corner turn-signal lamp outside headlight
        add_box(f"AmberCorner_{sy:+.0f}", (2.405, sy * 0.745, 0.84), (0.055, 0.11, 0.18), m["amber"], bevel=0.012)
        add_box(f"SideMarker_{sy:+.0f}", (2.30, sy * 0.865, 0.84), (0.10, 0.025, 0.08), m["amber"], bevel=0.006)

    # Lower painted front valance apron below grille
    add_box("FrontValance", (2.36, 0.0, 0.57), (0.09, 1.54, 0.16), m["brown"], bevel=0.015)

    # Iconic chrome steel front bumper with black rubber end-caps & mounting brackets (straight from photo!)
    add_box("FrontBumperChrome", (2.53, 0.0, 0.56), (0.14, 1.56, 0.145), m["chrome"], bevel=0.024, smooth=True)
    for sy in (-1.0, 1.0):
        add_box(f"BumperEndCap_{sy:+.0f}", (2.48, sy * 0.84, 0.56), (0.20, 0.14, 0.148), m["trim"], bevel=0.022, smooth=True)
        add_box(f"BumperBracket_{sy:+.0f}", (2.38, sy * 0.40, 0.52), (0.24, 0.05, 0.07), m["steel"], bevel=0.006)
        add_cyl(f"TowHook_{sy:+.0f}", (2.42, sy * 0.38, 0.44), (2.52, sy * 0.38, 0.44), 0.018, m["steel"], sides=10)

    # --- Sculpted Cab Floor, Lower Rockers, Cowl w/ Dual Wipers, Raked A-Pillars & Crowned Roof! ---
    add_box("CabFloor", (0.38, 0.0, 0.50), (1.28, 1.62, 0.09), m["interior"], bevel=0.012)
    for sy in (-1.0, 1.0):
        add_box(f"CabRocker_{sy:+.0f}", (0.38, sy * 0.82, 0.48), (1.24, 0.14, 0.11), m["brown"], bevel=0.018)
    # Firewall & sculpted cowl panel with vent grille
    add_box("Firewall", (0.98, 0.0, 0.82), (0.10, 1.66, 0.62), m["interior"], bevel=0.012)
    add_box("CowlTop", (0.97, 0.0, 1.13), (0.18, 1.68, 0.06), m["beige"], bevel=0.018, smooth=True)
    for wx in (-0.32, 0.24):
        add_box(f"CowlVent_{wx:+.1f}", (0.97, wx, 1.163), (0.08, 0.34, 0.010), m["trim"], bevel=0.003)
    # Dual black windshield wipers parked at bottom of raked windshield!
    for wy in (-0.36, 0.14):
        add_cyl(f"WiperArm_{wy:+.1f}", (0.94, wy, 1.175), (0.86, wy + 0.32, 1.245), 0.008, m["trim"], sides=8)
        add_box(f"WiperBlade_{wy:+.1f}", (0.86, wy + 0.32, 1.245), (0.014, 0.40, 0.016), m["trim"],
                rot=(0.0, math.radians(-30.0), math.radians(-10.0)), bevel=0.003)

    # Sculpted cab back wall (with curved upper tumblehome and rear window opening!)
    bm_bw = bmesh.new()
    # Lower solid cab back below rear window (Z = 0.50 .. 1.16)
    for iz, z in enumerate((0.50, 0.72, 0.94, 1.16)):
        hw = body_half_width(z) - 0.01
        v_lo_l = bm_bw.verts.new((-0.24, -hw, z))
        v_lo_r = bm_bw.verts.new((-0.24,  hw, z))
        v_in_l = bm_bw.verts.new((-0.14, -hw + 0.04, z))
        v_in_r = bm_bw.verts.new((-0.14,  hw - 0.04, z))
    bm_bw.free()
    add_box("CabBackLower", (-0.18, 0.0, 0.83), (0.11, 1.72, 0.66), m["livery"], bevel=0.018, livery_uv=True)
    # Rear window side pillars & top header with authentic cab tumblehome!
    for sy in (-1.0, 1.0):
        # Smooth raked A-pillar (tapers inward from beltline Y=0.84 to roof Y=0.74)
        add_cyl(f"APillar_{sy:+.0f}", (0.96, sy * 0.835, 1.12), (0.50, sy * 0.745, 1.71), 0.040, m["beige"], sides=14)
        # Black rubber windshield A-pillar gasket trim
        add_cyl(f"APillarTrim_{sy:+.0f}", (0.975, sy * 0.815, 1.13), (0.515, sy * 0.728, 1.70), 0.016, m["trim"], sides=10)
        # Sculpted B-pillar leaning gently inward with tumblehome (flush with roof drip rail)
        add_cyl(f"BPillar_{sy:+.0f}", (-0.17, sy * 0.855, 1.12), (-0.18, sy * 0.742, 1.71), 0.052, m["beige"], sides=14)
        # Flush tapered rear cab corner panel beside rear window (zero protruding edges!)
        bm_cc = bmesh.new()
        z_cc = [1.14, 1.32, 1.52, 1.70]
        g_cc_o, g_cc_i = [], []
        for zc in z_cc:
            hw_c = body_half_width(zc) - 0.006
            g_cc_o.append((bm_cc.verts.new((-0.225, sy * hw_c, zc)), bm_cc.verts.new((-0.225, sy * 0.56, zc))))
            g_cc_i.append((bm_cc.verts.new((-0.145, sy * (hw_c - 0.02), zc)), bm_cc.verts.new((-0.145, sy * 0.56, zc))))
        for iz in range(len(z_cc) - 1):
            bm_cc.faces.new((g_cc_o[iz][0], g_cc_o[iz][1], g_cc_o[iz + 1][1], g_cc_o[iz + 1][0]))
            bm_cc.faces.new((g_cc_i[iz][1], g_cc_i[iz][0], g_cc_i[iz + 1][0], g_cc_i[iz + 1][1]))
            bm_cc.faces.new((g_cc_o[iz][0], g_cc_i[iz][0], g_cc_i[iz + 1][0], g_cc_o[iz + 1][0]))
            bm_cc.faces.new((g_cc_i[iz][1], g_cc_o[iz][1], g_cc_o[iz + 1][1], g_cc_i[iz + 1][1]))
        _finish_bmesh_obj(f"CabCorner_{sy:+.0f}", bm_cc, m["beige"], smooth=True, livery_uv=False)
        # Roof side drip rail
        add_cyl(f"RoofDripRail_{sy:+.0f}", (0.50, sy * 0.745, 1.715), (-0.19, sy * 0.745, 1.715), 0.022, m["beige"], sides=12)

    # Rear cab window top header & black rubber gasket
    add_box("CabRearTop", (-0.19, 0.0, 1.67), (0.10, 1.48, 0.11), m["beige"], bevel=0.016, smooth=True)
    add_box("RearWindowGasketB", (-0.21, 0.0, 1.175), (0.03, 1.16, 0.032), m["trim"], bevel=0.005)
    add_box("RearWindowGasketT", (-0.21, 0.0, 1.615), (0.03, 1.16, 0.032), m["trim"], bevel=0.005)

    # Gently crowned sculpted cab roof (lofted smooth mesh, zero boxy sharp edges!)
    bm_rf = bmesh.new()
    rx_vals = [-0.21, -0.05, 0.16, 0.36, 0.51]
    ry_steps = 9
    rf_top = []
    rf_bot = []
    for ix, rx in enumerate(rx_vals):
        row_t = []
        row_b = []
        fx = ix / (len(rx_vals) - 1)
        x_crown = 0.024 * math.sin(fx * math.pi)
        hw = 0.748 - 0.012 * (fx * fx)
        for iy in range(ry_steps):
            fy = (iy / (ry_steps - 1)) * 2.0 - 1.0  # -1..+1
            ry = fy * hw
            y_crown = 0.036 * (1.0 - fy * fy)
            z_t = 1.715 + x_crown + y_crown
            z_b = z_t - 0.048
            row_t.append(bm_rf.verts.new((rx, ry, z_t)))
            row_b.append(bm_rf.verts.new((rx, ry, z_b)))
        rf_top.append(row_t)
        rf_bot.append(row_b)
    for ix in range(len(rx_vals) - 1):
        for iy in range(ry_steps - 1):
            bm_rf.faces.new((rf_top[ix][iy], rf_top[ix + 1][iy], rf_top[ix + 1][iy + 1], rf_top[ix][iy + 1]))
            bm_rf.faces.new((rf_bot[ix][iy], rf_bot[ix][iy + 1], rf_bot[ix + 1][iy + 1], rf_bot[ix + 1][iy]))
        bm_rf.faces.new((rf_top[ix][0], rf_bot[ix][0], rf_bot[ix + 1][0], rf_top[ix + 1][0]))
        bm_rf.faces.new((rf_top[ix][-1], rf_top[ix + 1][-1], rf_bot[ix + 1][-1], rf_bot[ix][-1]))
    for iy in range(ry_steps - 1):
        bm_rf.faces.new((rf_top[0][iy], rf_top[0][iy + 1], rf_bot[0][iy + 1], rf_bot[0][iy]))
        bm_rf.faces.new((rf_top[-1][iy], rf_bot[-1][iy], rf_bot[-1][iy + 1], rf_top[-1][iy + 1]))
    _finish_bmesh_obj("CabRoofSculpted", bm_rf, m["beige"], smooth=True, livery_uv=False)

    # --- Cab Interior (Dashboard, Steering Wheel, Shifter, Bench Seat & Headrests) ---
    add_box("Dashboard", (0.76, 0.0, 1.02), (0.34, 1.48, 0.24), m["interior"], bevel=0.03, smooth=True)
    add_box("GaugePod", (0.74, -0.38, 1.15), (0.20, 0.44, 0.11), m["trim"], bevel=0.02, smooth=True)
    add_cyl("SteeringColumn", (0.86, -0.38, 0.94), (0.60, -0.38, 1.08), 0.026, m["trim"], sides=12)
    # 3-spoke steering wheel rim (18 segments)
    sw_c = Vector((0.60, -0.38, 1.08))
    sw_n = Vector((0.86, 0.0, -0.50)).normalized()
    sw_u = Vector((0.0, 1.0, 0.0))
    sw_v = sw_n.cross(sw_u).normalized()
    for si in range(16):
        a0 = 2.0 * math.pi * si / 16.0
        a1 = 2.0 * math.pi * (si + 1) / 16.0
        p0 = sw_c + (sw_u * math.cos(a0) + sw_v * math.sin(a0)) * 0.175
        p1 = sw_c + (sw_u * math.cos(a1) + sw_v * math.sin(a1)) * 0.175
        add_cyl(f"SteerRim_{si}", p0, p1, 0.015, m["trim"], sides=8)
    add_cyl("GearShifter", (0.58, -0.02, 0.56), (0.48, -0.02, 0.92), 0.012, m["steel"], sides=8)
    add_cyl("ShiftKnob", (0.48, -0.02, 0.91), (0.48, -0.02, 0.96), 0.026, m["trim"], sides=10)
    # Bench seat cushion, backrest & headrests (visible through windshield!)
    add_box("BenchSeat", (0.20, 0.0, 0.67), (0.50, 1.44, 0.16), m["seat"], bevel=0.035, smooth=True)
    add_box("BenchBack", (-0.04, 0.0, 0.98), (0.14, 1.44, 0.54), m["seat"], rot=(0.0, math.radians(-11.0), 0.0), bevel=0.03, smooth=True)
    for hy in (-0.38, 0.38):
        add_box(f"Headrest_{hy:+.1f}", (-0.08, hy, 1.34), (0.11, 0.24, 0.16), m["trim"], bevel=0.028, smooth=True)

    # --- Pickup Bed Floor, Bulkhead, Taillights, Rear Bumper & Cargo ---
    add_box("BedFloor", (-1.32, 0.0, 0.63), (2.20, 1.56, 0.06), m["steel"], bevel=0.008)
    for ry in (-0.54, -0.36, -0.18, 0.0, 0.18, 0.36, 0.54):
        add_box(f"BedRib_{ry:+.2f}", (-1.32, ry, 0.668), (2.14, 0.045, 0.016), m["steel"], bevel=0.004)
    add_box("BedBulkhead", (-0.25, 0.0, 0.90), (0.06, 1.62, 0.50), m["beige"], bevel=0.01)

    # Recessed vertical rear taillights & chrome rear step bumperettes
    for sy in (-1.0, 1.0):
        add_box(f"RearCornerPost_{sy:+.0f}", (-2.42, sy * 0.82, 0.84), (0.09, 0.14, 0.58), m["livery"], bevel=0.015, livery_uv=True)
        add_box(f"TailRed_{sy:+.0f}", (-2.47, sy * 0.82, 0.93), (0.032, 0.095, 0.14), m["taillight"], bevel=0.008)
        add_box(f"TailAmber_{sy:+.0f}", (-2.47, sy * 0.82, 0.78), (0.032, 0.095, 0.10), m["amber"], bevel=0.008)
        add_box(f"RearBumperette_{sy:+.0f}", (-2.50, sy * 0.66, 0.52), (0.14, 0.42, 0.11), m["chrome"], bevel=0.018, smooth=True)
    add_box("RearCenterStep", (-2.49, 0.0, 0.50), (0.14, 0.88, 0.08), m["steel"], bevel=0.010)

    # Cargo bed details: 12.7 mm green ammo crates & spare jerrycan
    add_box("AmmoCrateL", (-0.64, -0.56, 0.80), (0.50, 0.30, 0.25), m["crate"], rot=(0.0, 0.0, math.radians(4.0)), bevel=0.012)
    add_box("AmmoCrateR", (-0.66, 0.55, 0.80), (0.48, 0.28, 0.24), m["crate"], rot=(0.0, 0.0, math.radians(-6.0)), bevel=0.012)
    add_box("JerryCan", (-0.42, 0.60, 0.88), (0.18, 0.34, 0.44), m["brown"], bevel=0.022)

    # --- Heavy Welded A-Frame Bed DShK Pedestal (Matching the Photo's Forward-Braced Tripod Post!) ---
    # Pedestal top mount centered at (-1.16, 0.0, 1.90) — exact alignment with SupportYaw in RiverfrontTechnical.cpp!
    add_box("PedestalBase", (-1.16, 0.0, 0.675), (0.58, 0.58, 0.032), m["steel"], bevel=0.006)
    add_cyl("PedestalMainPost", (-1.16, 0.0, 0.68), (-1.16, 0.0, 1.88), 0.056, m["steel"], sides=16)
    add_cyl("PedestalCollar", (-1.16, 0.0, 1.83), (-1.16, 0.0, 1.92), 0.082, m["steel"], sides=18)
    # Forward & lateral A-frame gusset legs bolted straight into bed floor/headboard (just like photo!)
    add_cyl("AFrameLegFL", (-0.42, -0.44, 0.68), (-1.12, -0.04, 1.66), 0.034, m["steel"], sides=12)
    add_cyl("AFrameLegFR", (-0.42,  0.44, 0.68), (-1.12,  0.04, 1.66), 0.034, m["steel"], sides=12)
    add_cyl("AFrameLegRL", (-1.42, -0.58, 0.68), (-1.16, -0.05, 1.44), 0.030, m["steel"], sides=12)
    add_cyl("AFrameLegRR", (-1.42,  0.58, 0.68), (-1.16,  0.05, 1.44), 0.030, m["steel"], sides=12)
    add_cyl("AFrameCross", (-0.78, -0.26, 1.18), (-0.78,  0.26, 1.18), 0.024, m["steel"], sides=10)


# =============================================================================
# 2. SM_Technical_Hood (Sculpted Crowned Hood w/ Power Bulge; Hinge X=1.00, Z=1.12)
# =============================================================================

HOOD_ORIGIN = (1.00, 0.0, 1.12)


def build_hood(m: dict):
    bm = bmesh.new()
    nx, ny = 10, 13
    top_g = []
    bot_g = []
    for ix in range(nx):
        fx = ix / (nx - 1)  # 0 = rear cowl (X=1.00), 1 = front nose (X=2.40)
        x = 1.00 + fx * 1.40
        hw = 0.855 - 0.055 * (fx * fx)
        z_drop = -0.058 * (fx * fx) - (0.045 if ix == nx - 1 else 0.0)
        row_t = []
        row_b = []
        for iy in range(ny):
            fy = (iy / (ny - 1)) * 2.0 - 1.0  # -1..+1
            y = fy * hw
            # Gentle transverse automotive crown + classic subtle center hood bulge
            crown = 0.032 * (1.0 - fy * fy)
            bulge = 0.016 * math.exp(-((fy / 0.36) ** 2)) * (1.0 - 0.35 * fx)
            z_t = 1.132 + z_drop + crown + bulge
            z_b = z_t - 0.036
            row_t.append(bm.verts.new((x, y, z_t)))
            row_b.append(bm.verts.new((x, y, z_b)))
        top_g.append(row_t)
        bot_g.append(row_b)

    for ix in range(nx - 1):
        for iy in range(ny - 1):
            bm.faces.new((top_g[ix][iy], top_g[ix + 1][iy], top_g[ix + 1][iy + 1], top_g[ix][iy + 1]))
            bm.faces.new((bot_g[ix][iy], bot_g[ix][iy + 1], bot_g[ix + 1][iy + 1], bot_g[ix + 1][iy]))
        bm.faces.new((top_g[ix][0], bot_g[ix][0], bot_g[ix + 1][0], top_g[ix + 1][0]))
        bm.faces.new((top_g[ix][-1], top_g[ix + 1][-1], bot_g[ix + 1][-1], bot_g[ix][-1]))
    for iy in range(ny - 1):
        bm.faces.new((top_g[0][iy], top_g[0][iy + 1], bot_g[0][iy + 1], bot_g[0][iy]))
        bm.faces.new((top_g[-1][iy], bot_g[-1][iy], bot_g[-1][iy + 1], top_g[-1][iy + 1]))
    _finish_bmesh_obj("HoodSculpted", bm, m["beige"], smooth=True, livery_uv=False)
    shift_all_parts((-HOOD_ORIGIN[0], -HOOD_ORIGIN[1], -HOOD_ORIGIN[2]))


# =============================================================================
# 3 & 4. SM_Technical_DoorL / DoorR (Curved Tumblehome Door + Stalk Wing Mirror)
# =============================================================================

DOOR_L_ORIGIN = (0.98, -0.88, 0.78)
DOOR_R_ORIGIN = (0.98,  0.88, 0.78)


def build_door(m: dict, side_sign: float):
    origin = DOOR_L_ORIGIN if side_sign < 0 else DOOR_R_ORIGIN
    # Curved lower door skin matching body_half_width(z) & side_livery UVs seamlessly!
    bm = bmesh.new()
    xs = [0.98 - 1.12 * (i / 6.0) for i in range(7)][::-1]  # -0.14 .. +0.98
    zs = [0.51, 0.62, 0.76, 0.91, 1.04, 1.14]
    out_g = []
    in_g = []
    for x in xs:
        col_o = []
        col_i = []
        for z in zs:
            crease = -0.008 * math.exp(-((z - 0.91) / 0.024) ** 2)
            yo = (body_half_width(z) + crease) * side_sign
            yi = (body_half_width(z) - 0.075) * side_sign
            col_o.append(bm.verts.new((x, yo, z)))
            col_i.append(bm.verts.new((x, yi, z)))
        out_g.append(col_o)
        in_g.append(col_i)
    for ix in range(len(xs) - 1):
        for iz in range(len(zs) - 1):
            if side_sign > 0:
                bm.faces.new((out_g[ix][iz], out_g[ix + 1][iz], out_g[ix + 1][iz + 1], out_g[ix][iz + 1]))
                bm.faces.new((in_g[ix][iz], in_g[ix][iz + 1], in_g[ix + 1][iz + 1], in_g[ix + 1][iz]))
            else:
                bm.faces.new((out_g[ix][iz], out_g[ix][iz + 1], out_g[ix + 1][iz + 1], out_g[ix + 1][iz]))
                bm.faces.new((in_g[ix][iz], in_g[ix + 1][iz], in_g[ix + 1][iz + 1], in_g[ix][iz + 1]))
        bm.faces.new((out_g[ix][-1], out_g[ix + 1][-1], in_g[ix + 1][-1], in_g[ix][-1]))
        bm.faces.new((in_g[ix][0], in_g[ix + 1][0], out_g[ix + 1][0], out_g[ix][0]))
    for iz in range(len(zs) - 1):
        bm.faces.new((in_g[0][iz], out_g[0][iz], out_g[0][iz + 1], in_g[0][iz + 1]))
        bm.faces.new((out_g[-1][iz], in_g[-1][iz], in_g[-1][iz + 1], out_g[-1][iz + 1]))
    _finish_bmesh_obj("DoorSkin", bm, m["livery"], smooth=True, livery_uv=True)

    # Window frame molding & vent-window divider bar (classic 1980s Hilux quarter-vent glass!)
    add_cyl("DoorTopFrame", (0.50, side_sign * 0.748, 1.69), (-0.14, side_sign * 0.748, 1.69), 0.018, m["beige"], sides=10)
    add_cyl("DoorFrontFrame", (0.95, side_sign * 0.842, 1.13), (0.50, side_sign * 0.748, 1.69), 0.018, m["beige"], sides=10)
    add_cyl("DoorRearFrame", (-0.14, side_sign * 0.850, 1.13), (-0.14, side_sign * 0.748, 1.69), 0.020, m["beige"], sides=10)
    add_cyl("VentGlassPost", (0.64, side_sign * 0.842, 1.14), (0.61, side_sign * 0.770, 1.54), 0.012, m["trim"], sides=8)
    add_box("WindowSillStrip", (0.42, side_sign * 0.865, 1.142), (1.10, 0.022, 0.024), m["trim"], bevel=0.004)
    # Chrome door pull handle & keyhole
    add_box("DoorHandle", (0.04, side_sign * 0.902, 0.99), (0.145, 0.032, 0.040), m["chrome"], bevel=0.008)
    # Rectangular black door-mounted wing mirror on twin stalk arm (matching photo!)
    add_cyl("MirrorStalk", (0.72, side_sign * 0.88, 1.11), (0.74, side_sign * 1.03, 1.24), 0.012, m["trim"], sides=8)
    add_box("MirrorHead", (0.73, side_sign * 1.045, 1.27), (0.055, 0.145, 0.175), m["trim"], bevel=0.014, smooth=True)
    add_box("MirrorGlass", (0.70, side_sign * 1.045, 1.27), (0.010, 0.125, 0.155), m["chrome"], bevel=0.002)

    shift_all_parts((-origin[0], -origin[1], -origin[2]))


# =============================================================================
# 5. SM_Technical_Tailgate (Stamped Tailgate w/ Chrome Latch; Hinge X=-2.42, Z=0.58)
# =============================================================================

TAILGATE_ORIGIN = (-2.42, 0.0, 0.58)


def build_tailgate(m: dict):
    add_box("TailgateMain", (-2.42, 0.0, 0.855), (0.085, 1.52, 0.52), m["beige"], bevel=0.018, smooth=True)
    add_box("TailgateTopLip", (-2.42, 0.0, 1.125), (0.105, 1.54, 0.042), m["beige"], bevel=0.012, smooth=True)
    add_box("TailgateStripe", (-2.462, 0.0, 0.89), (0.012, 1.48, 0.068), m["brown"], bevel=0.003)
    add_box("TailgateLatch", (-2.468, 0.0, 1.04), (0.028, 0.22, 0.055), m["chrome"], bevel=0.006)
    shift_all_parts((-TAILGATE_ORIGIN[0], -TAILGATE_ORIGIN[1], -TAILGATE_ORIGIN[2]))


# =============================================================================
# 6 & 7. SM_Technical_GlassIntact & SM_Technical_GlassBroken
# =============================================================================

def build_glass_intact(m: dict):
    # True trapezoid raked windshield matching exact cab tumblehome from cowl (Y=±0.81) to roof (Y=±0.72)!
    bm = bmesh.new()
    th = 0.014
    pts_f = [(0.96, -0.81, 1.14), (0.96, 0.81, 1.14), (0.51, 0.72, 1.70), (0.51, -0.72, 1.70)]
    pts_b = [(x - th, y, z) for (x, y, z) in pts_f]
    vf = [bm.verts.new(p) for p in pts_f]
    vb = [bm.verts.new(p) for p in pts_b]
    bm.faces.new((vf[0], vf[1], vf[2], vf[3]))
    bm.faces.new((vb[3], vb[2], vb[1], vb[0]))
    for i in range(4):
        j = (i + 1) % 4
        bm.faces.new((vf[i], vb[i], vb[j], vf[j]))
    _finish_bmesh_obj("Windshield", bm, m["glass"], smooth=False, livery_uv=False)
    # Rear cab window
    add_box("RearWindow", (-0.20, 0.0, 1.395), (0.016, 1.14, 0.42), m["glass"], bevel=0.0)


def build_glass_broken(m: dict):
    # Jagged translucent-frosted glass shards clinging around the shattered windshield & rear frame
    for sy in (-0.64, -0.36, 0.36, 0.64):
        add_box(f"WS_ShardT_{sy:+.2f}", (0.56, sy, 1.63), (0.014, 0.19, 0.14), m["shard"],
                rot=(math.radians(sy * 12), math.radians(-38.0), math.radians(sy * 14)), bevel=0.0)
        add_box(f"WS_ShardB_{sy:+.2f}", (0.90, sy * 0.96, 1.21), (0.014, 0.21, 0.14), m["shard"],
                rot=(math.radians(-sy * 14), math.radians(-38.0), math.radians(-sy * 11)), bevel=0.0)
    for sy in (-0.46, 0.46):
        add_box(f"RW_Shard_{sy:+.2f}", (-0.20, sy, 1.24), (0.014, 0.18, 0.14), m["shard"],
                rot=(0.0, 0.0, math.radians(sy * 16)), bevel=0.0)


# =============================================================================
# 8. SM_Technical_Wheel (High-Res Sculpted Off-Road Tire R=0.41m + 3D Tread Lugs + 6-Lug Deep-Dish Rim)
# =============================================================================

def build_wheel(m: dict):
    # Revolved off-road tire profile (24 radial segs x 12 cross-section rings) balanced for RTS LOD budgets.
    bm = bmesh.new()
    segs = 24
    r_rim = 0.232
    r_outer = WHEEL_RADIUS
    half_w = WHEEL_WIDTH * 0.5
    # Cross-section profile in (y, r) tracing from inner bead -> bulged sidewall -> shoulder -> flat crown -> other side
    prof = [
        (-half_w * 0.78, r_rim),
        (-half_w * 0.96, r_rim + 0.045),
        (-half_w * 1.03, r_rim + 0.105),  # Realistic off-road sidewall bulge!
        (-half_w * 0.96, r_outer - 0.028),
        (-half_w * 0.76, r_outer - 0.004),
        (-half_w * 0.30, r_outer),
        ( half_w * 0.30, r_outer),
        ( half_w * 0.76, r_outer - 0.004),
        ( half_w * 0.96, r_outer - 0.028),
        ( half_w * 1.03, r_rim + 0.105),
        ( half_w * 0.96, r_rim + 0.045),
        ( half_w * 0.78, r_rim),
    ]
    rings = []
    for s in range(segs):
        a = 2.0 * math.pi * s / segs
        ca, sa = math.cos(a), math.sin(a)
        ring = []
        for py, pr in prof:
            ring.append(bm.verts.new((ca * pr, py, sa * pr)))
        rings.append(ring)
    n_p = len(prof)
    for s in range(segs):
        sn = (s + 1) % segs
        for p in range(n_p - 1):
            bm.faces.new((rings[s][p], rings[sn][p], rings[sn][p + 1], rings[s][p + 1]))
    _finish_bmesh_obj("TireCarcass", bm, m["tire"], smooth=True, livery_uv=False, tile=1.4)

    # 20 staggered 3D mud-terrain tread lugs around crown & shoulders.
    for i in range(20):
        a = 2.0 * math.pi * i / 20.0
        for row_y, phase in ((-0.088, 0.0), (0.0, 0.11), (0.088, 0.05)):
            aa = a + phase
            tx = math.cos(aa) * (r_outer - 0.002)
            tz = math.sin(aa) * (r_outer - 0.002)
            add_box(f"Lug_{i}_{row_y:+.2f}", (tx, row_y, tz), (0.026, 0.068, 0.056), m["tire"],
                    rot=(0.0, -aa, 0.0), bevel=0.004)

    # True hollow deep-dish Toyota steel wheel rim (revolved concave dish so lug nuts & 4x4 hub are deeply recessed!)
    bm_r = bmesh.new()
    r_segs = 32
    # Trace revolved rim profile from inner edge -> concave inner dish -> central lug flange -> concave outer dish -> outer rolled lip!
    rim_prof = [
        (-half_w * 0.78, r_rim + 0.008),
        (-half_w * 0.80, r_rim - 0.012),
        (-half_w * 0.52, r_rim - 0.022),
        (-half_w * 0.14, r_rim - 0.068),
        (-half_w * 0.12, 0.055),
        ( half_w * 0.12, 0.055),
        ( half_w * 0.14, r_rim - 0.068),
        ( half_w * 0.52, r_rim - 0.022),
        ( half_w * 0.80, r_rim - 0.012),
        ( half_w * 0.78, r_rim + 0.008),
    ]
    r_rings = []
    for s in range(r_segs):
        a = 2.0 * math.pi * s / r_segs
        ca, sa = math.cos(a), math.sin(a)
        r_rings.append([bm_r.verts.new((ca * pr, py, sa * pr)) for (py, pr) in rim_prof])
    for s in range(r_segs):
        sn = (s + 1) % r_segs
        for p in range(len(rim_prof) - 1):
            bm_r.faces.new((r_rings[s][p], r_rings[sn][p], r_rings[sn][p + 1], r_rings[s][p + 1]))
    _finish_bmesh_obj("DeepDishRim", bm_r, m["rim"], smooth=True, livery_uv=False, tile=1.2)

    # Dark recessed steel-wheel dish cooling slots (6 kidney/round cutouts) + 6 chrome lug nuts + 4x4 locking hub!
    for sy in (-1.0, 1.0):
        # Dark recessed inner bolt-circle shadow ring & 6 stamped ventilation slots
        for vi in range(6):
            va = 2.0 * math.pi * (vi + 0.5) / 6.0
            vx = math.cos(va) * 0.155
            vz = math.sin(va) * 0.155
            add_cyl(f"RimSlot_{sy:+.0f}_{vi}", (vx, sy * 0.022, vz), (vx, sy * 0.048, vz), 0.024, m["trim"], sides=12)
        # Locking 4x4 center hub projecting cleanly out of the deep dish
        add_cyl(f"HubCap_{sy:+.0f}", (0.0, sy * 0.01, 0.0), (0.0, sy * 0.115, 0.0), 0.056, m["steel"], sides=18)
        add_cyl(f"HubFlange_{sy:+.0f}", (0.0, sy * 0.01, 0.0), (0.0, sy * 0.042, 0.0), 0.118, m["rim"], sides=20)
        add_cyl(f"HubDial_{sy:+.0f}", (0.0, sy * 0.105, 0.0), (0.0, sy * 0.132, 0.0), 0.036, m["trim"], sides=14)
        # 6 crisp chrome lug nuts clearly visible inside the recessed steel dish!
        for li in range(6):
            la = 2.0 * math.pi * li / 6.0
            lx = math.cos(la) * 0.088
            lz = math.sin(la) * 0.088
            add_cyl(f"LugNut_{sy:+.0f}_{li}", (lx, sy * 0.030, lz), (lx, sy * 0.068, lz), 0.013, m["chrome"], sides=6)


# =============================================================================
# 9. SM_Technical_Strut (Articulated Hydraulic Shock & Coil Strut: 0,0,0 -> 0,0,-0.42 m)
# =============================================================================

def build_strut(m: dict):
    # Upper mounting eyelet + dust boot
    add_cyl("StrutTopMount", (0.0, -0.03, 0.0), (0.0, 0.03, 0.0), 0.028, m["steel"], sides=12)
    # Yellow off-road heavy-duty shock absorber body (visible inside wheel arch!)
    add_cyl("ShockBody", (0.0, 0.0, -0.02), (0.0, 0.0, -0.25), 0.036, m["shock"], sides=14)
    # Chrome lower piston rod extending down to axle mount
    add_cyl("ShockPiston", (0.0, 0.0, -0.24), (0.0, 0.0, -0.42), 0.016, m["chrome"], sides=12)
    # Coiled steel suspension spring rings wrapping upper shock body
    for ci in range(6):
        cz = -0.045 - ci * 0.038
        for si in range(10):
            a0 = 2.0 * math.pi * si / 10.0
            a1 = 2.0 * math.pi * (si + 1) / 10.0
            p0 = (math.cos(a0) * 0.056, math.sin(a0) * 0.056, cz - (si / 10.0) * 0.036)
            p1 = (math.cos(a1) * 0.056, math.sin(a1) * 0.056, cz - ((si + 1) / 10.0) * 0.036)
            add_cyl(f"Coil_{ci}_{si}", p0, p1, 0.0085, m["trim"], sides=6)
    # Lower axle clevis bracket
    add_box("StrutBottomClevis", (0.0, 0.0, -0.42), (0.06, 0.07, 0.04), m["steel"], bevel=0.006)


# =============================================================================
# 10. SM_Technical_ChassisWreck (Scorched Blown-Apart Skeleton Matching Rev 2)
# =============================================================================

def build_chassis_wreck(m: dict):
    # Charred bent ladder rails & axles
    for sy in (-0.38, 0.38):
        add_box(f"WreckRail_{sy:+.0f}", (0.02, sy, 0.38), (4.55, 0.09, 0.12), m["wreck"],
                rot=(0.0, math.radians(sy * 2.0), 0.0), bevel=0.008)
    for ax in (FRONT_AXLE_X, REAR_AXLE_X):
        add_cyl(f"WreckAxle_{ax:+.1f}", (ax, -0.78, 0.34), (ax, 0.78, 0.34), 0.046, m["wreck"], sides=12)
    # Twisted scorched front bumper & charred engine block
    add_box("WreckBumper", (2.46, 0.06, 0.44), (0.14, 1.62, 0.14), m["wreck"],
            rot=(math.radians(8.0), math.radians(-5.0), math.radians(-9.0)), bevel=0.015)
    add_box("WreckEngine", (1.64, 0.02, 0.72), (0.64, 0.38, 0.38), m["rust"],
            rot=(math.radians(6.0), math.radians(-8.0), math.radians(5.0)), bevel=0.02)
    # Blown-out crumpled fenders
    for sy in (-1.0, 1.0):
        add_box(f"WreckFender_{sy:+.0f}", (1.64, sy * 0.90, 0.78), (1.28, 0.14, 0.34), m["wreck"],
                rot=(math.radians(sy * 20.0), math.radians(-6.0), math.radians(sy * 8.0)), bevel=0.018)
    # Charred cab floor, firewall, snapped A-pillars & crumpled sagging roof
    add_box("WreckCabFloor", (0.36, 0.0, 0.46), (1.26, 1.56, 0.08), m["rust"], bevel=0.01)
    add_box("WreckFirewall", (0.96, 0.0, 0.78), (0.10, 1.56, 0.56), m["wreck"], bevel=0.01)
    add_box("WreckCabBack", (-0.18, 0.0, 0.78), (0.10, 1.58, 0.58), m["wreck"], bevel=0.01)
    add_cyl("WreckAPillarL", (0.94, -0.78, 1.04), (0.56, -0.70, 1.52), 0.036, m["wreck"], sides=10)
    add_cyl("WreckAPillarR", (0.94,  0.78, 1.04), (0.76,  0.84, 1.38), 0.036, m["wreck"], sides=10)
    add_cyl("WreckBPillarL", (-0.16, -0.78, 1.04), (-0.18, -0.70, 1.56), 0.048, m["wreck"], sides=10)
    add_cyl("WreckBPillarR", (-0.16,  0.78, 1.04), (-0.22,  0.80, 1.46), 0.048, m["wreck"], sides=10)
    add_box("WreckRoof", (0.18, -0.04, 1.54), (0.88, 1.48, 0.055), m["wreck"],
            rot=(math.radians(-11.0), math.radians(9.0), math.radians(-4.0)), bevel=0.012)
    # Scorched pickup bed floor, blown-out bed walls & snapped pedestal stump
    add_box("WreckBedFloor", (-1.32, 0.0, 0.56), (2.18, 1.52, 0.06), m["rust"], bevel=0.008)
    for sy in (-1.0, 1.0):
        add_box(f"WreckBedWall_{sy:+.0f}", (-1.32, sy * 0.90, 0.84), (2.14, 0.10, 0.44), m["wreck"],
                rot=(math.radians(sy * 26.0), math.radians(sy * 3.0), math.radians(sy * 5.0)), bevel=0.014)
    add_cyl("WreckPedestalStump", (-1.16, 0.0, 0.58), (-1.12, 0.08, 1.18), 0.052, m["wreck"], sides=12)
    # 1 remaining burned bare steel rim on RL axle (other 3 wheels blasted flying!)
    add_cyl("WreckBareRimRL", (REAR_AXLE_X, -WHEEL_TRACK_Y - 0.08, 0.25), (REAR_AXLE_X, -WHEEL_TRACK_Y + 0.08, 0.25), 0.24, m["rust"], sides=20)


# =============================================================================
# Cycles Studio Review Renderer
# =============================================================================

def render_studio_review(out_png: Path, title: str, glb_placements: list[tuple[Path, tuple, tuple]], cam_views: list[tuple]):
    reset_scene()
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 48
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 960
    scene.render.resolution_y = 640
    scene.render.image_settings.file_format = "PNG"
    scene.view_settings.view_transform = "AgX"

    world = bpy.data.worlds.new("StudioWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.48, 0.52, 0.56, 1.0)
        bg.inputs["Strength"].default_value = 0.72

    bpy.ops.mesh.primitive_plane_add(size=24.0, location=(0.0, 0.0, 0.0))
    floor = bpy.context.active_object
    floor.data.materials.append(make_mat("StudioFloor", (0.52, 0.48, 0.42), metal=0.0, rough=0.88))

    bpy.ops.object.light_add(type="SUN", location=(6.0, -6.0, 10.0))
    sun = bpy.context.active_object
    sun.data.energy = 3.2
    sun.rotation_euler = (math.radians(46), math.radians(16), math.radians(38))

    bpy.ops.object.light_add(type="AREA", location=(-6.0, 5.5, 5.0))
    fill = bpy.context.active_object
    fill.data.energy = 200.0
    fill.data.size = 5.0

    for glb_path, loc, rot in glb_placements:
        bpy.ops.import_scene.gltf(filepath=str(glb_path))
        root_objs = [o for o in bpy.context.selected_objects if o.parent is None]
        for o in root_objs:
            o.location = Vector(loc)
            o.rotation_euler = tuple(math.radians(r) for r in rot)

    cam_data = bpy.data.cameras.new("ReviewCam")
    cam_data.lens = 48.0
    cam_obj = bpy.data.objects.new("ReviewCam", cam_data)
    scene.collection.objects.link(cam_obj)
    scene.camera = cam_obj

    imgs = []
    tmp_dir = REVIEW / "_tmp"
    tmp_dir.mkdir(parents=True, exist_ok=True)
    for idx, (eye, target) in enumerate(cam_views):
        cam_obj.location = Vector(eye)
        direction = Vector(target) - Vector(eye)
        cam_obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
        p = tmp_dir / f"v_{idx}.png"
        scene.render.filepath = str(p)
        bpy.ops.render.render(write_still=True)
        imgs.append(Image.open(p).convert("RGB"))

    out_png.parent.mkdir(parents=True, exist_ok=True)
    sheet = Image.new("RGB", (960 * len(imgs), 640 + 40), (24, 26, 30))
    for i, im in enumerate(imgs):
        sheet.paste(im, (i * 960, 40))
    draw = ImageDraw.Draw(sheet)
    draw.text((16, 12), title, fill=(235, 238, 240))
    sheet.save(out_png)
    print(f"RENDERED {out_png}")


def main():
    ASSETS.mkdir(parents=True, exist_ok=True)
    REVIEW.mkdir(parents=True, exist_ok=True)
    tex = generate_textures()

    builders = [
        ("SM_Technical_Body", build_body),
        ("SM_Technical_Hood", build_hood),
        ("SM_Technical_DoorL", lambda m: build_door(m, -1.0)),
        ("SM_Technical_DoorR", lambda m: build_door(m, +1.0)),
        ("SM_Technical_Tailgate", build_tailgate),
        ("SM_Technical_GlassIntact", build_glass_intact),
        ("SM_Technical_GlassBroken", build_glass_broken),
        ("SM_Technical_Wheel", build_wheel),
        ("SM_Technical_Strut", build_strut),
        ("SM_Technical_ChassisWreck", build_chassis_wreck),
    ]

    glbs: dict[str, Path] = {}
    for name, fn in builders:
        reset_scene()
        m = make_palette(tex)
        fn(m)
        glbs[name] = join_and_export_glb(name, ASSETS)

    # Assemble editable master .blend scene showing full Revision 2 pickup technical!
    reset_scene()
    m = make_palette(tex)
    build_body(m)
    bpy.ops.wm.save_as_mainfile(filepath=str(ASSETS / "Taliban_Technical.blend"))

    wheel_coords = [
        (FRONT_AXLE_X, -WHEEL_TRACK_Y, WHEEL_RADIUS),
        (FRONT_AXLE_X,  WHEEL_TRACK_Y, WHEEL_RADIUS),
        (REAR_AXLE_X,  -WHEEL_TRACK_Y, WHEEL_RADIUS),
        (REAR_AXLE_X,   WHEEL_TRACK_Y, WHEEL_RADIUS),
    ]
    strut_coords = [
        (FRONT_AXLE_X, -0.58, 0.80),
        (FRONT_AXLE_X,  0.58, 0.80),
        (REAR_AXLE_X,  -0.58, 0.80),
        (REAR_AXLE_X,   0.58, 0.80),
    ]
    assembled = [
        (glbs["SM_Technical_Body"], (0, 0, 0), (0, 0, 0)),
        (glbs["SM_Technical_Hood"], HOOD_ORIGIN, (0, 0, 0)),
        (glbs["SM_Technical_DoorL"], DOOR_L_ORIGIN, (0, 0, 0)),
        (glbs["SM_Technical_DoorR"], DOOR_R_ORIGIN, (0, 0, 0)),
        (glbs["SM_Technical_Tailgate"], TAILGATE_ORIGIN, (0, 0, 0)),
        (glbs["SM_Technical_GlassIntact"], (0, 0, 0), (0, 0, 0)),
    ] + [(glbs["SM_Technical_Wheel"], wc, (0, 0, 0)) for wc in wheel_coords] \
      + [(glbs["SM_Technical_Strut"], sc, (0, 0, 0)) for sc in strut_coords]

    # Render front-left 3/4 (matching the user's reference photo angle!) + rear-right 3/4 + tight wheel-arch close-up!
    render_studio_review(
        REVIEW / "Technical_assembled_review.png",
        "Revision 2 Taliban Technical (Sculpted Desert Toyota Pickup, Circular Wheel Arches, Off-Road Tires & Shocks)",
        assembled,
        [
            ((5.4, -3.5, 1.48), (0.25, 0.0, 0.85)),   # Matches user reference photo 3/4 front-left angle!
            ((-5.2, 3.6, 1.85), (-0.15, 0.0, 0.90)),  # Rear-right 3/4 showing bed, A-frame mount, taillights & rear arch
            ((2.1, -2.35, 0.62), (1.30, -0.65, 0.56)), # Close-up of front circular wheel arch, off-road tire fitment & strut!
        ],
    )
    render_studio_review(
        REVIEW / "Technical_wreck_review.png",
        "Revision 2 SM_Technical_ChassisWreck (Catastrophic AT-4 Kill Scorched Skeleton)",
        [(glbs["SM_Technical_ChassisWreck"], (0, 0, 0), (0, 0, 0))],
        [
            ((4.9, -3.6, 1.75), (0.0, 0.0, 0.72)),
            ((-4.9, 3.6, 1.85), (0.0, 0.0, 0.72)),
        ],
    )


if __name__ == "__main__":
    main()
