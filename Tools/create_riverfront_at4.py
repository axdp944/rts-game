"""Generate high-detail M136 AT4 launcher and 84mm HEAT rocket 3D assets for Riverfront.

Run with the project's Blender Python interpreter:
  Intermediate\\ApacheArtPython\\Scripts\\python.exe Tools\\create_riverfront_at4.py

Canonical coordinates (matching SM_OPFOR_RPGTube / SM_OPFOR_RPGRocket):
  - Metres, Z-up, +X forward (muzzle), -X rear (venturi backblast nozzle).
  - Launcher origin (0, 0, 0) sits on the centerline above the right shoulder rest:
      * Total length: 1.025 m (-0.505 m rear bumper to +0.520 m front muzzle bumper)
      * Right-hand firing mechanism: X ≈ +0.15 m
      * Left-hand folding forward grip: X ≈ +0.37 m, Z ≈ -0.105 m
      * Yellow HEAT ordnance band: X ≈ +0.24 m
  - Exports single-mesh GLBs + editable US_AT4.blend to SourceAssets/Riverfront/AT4/
    and Cycles studio review sheets to ReferenceArchive/Riverfront/AT4/studio-reviews/.
"""

from __future__ import annotations

import argparse
import math
from pathlib import Path

import bpy
import bmesh
import numpy as np
from mathutils import Euler, Matrix, Vector
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "SourceAssets/Riverfront/AT4"
TEX_DIR = ASSETS / "Textures"
REVIEW = ROOT / "ReferenceArchive/Riverfront/AT4/studio-reviews"


# =============================================================================
# Procedural AT4 Fiberglass Tube & Stencil Texture (1024x512 RGBA)
# =============================================================================

def generate_at4_tube_texture() -> Path:
    """Create crisp US Army M136 AT4 olive fiberglass wrap with yellow HEAT band and white stencils.

    UV mapping on main barrel cylinder:
      U in [0, 1] maps linearly along X from -0.40 m (rear) to +0.48 m (front).
      V in [0, 1] wraps around the circumference (0.0 = bottom, 0.25 = right/+Y, 0.5 = top, 0.75 = left/-Y).
    """
    TEX_DIR.mkdir(parents=True, exist_ok=True)
    w, h = 1024, 512

    rng = np.random.default_rng(13684)
    # Subtle fine matte fiberglass weave & micro-mottle
    u_grid = np.linspace(0.0, 1.0, w, dtype=np.float32)[None, :]
    v_grid = np.linspace(0.0, 1.0, h, dtype=np.float32)[:, None]

    weave = (
        0.5
        + 0.25 * np.sin((u_grid * 140.0 + v_grid * 90.0) * math.tau)
        + 0.25 * np.sin((u_grid * 140.0 - v_grid * 90.0) * math.tau)
    )
    grain = rng.normal(0.0, 0.032, (h, w)).astype(np.float32)

    # Authentic US Army CARC Olive Drab fiberglass (dark warm matte green)
    base_r = 66.0 + 7.5 * weave + grain * 120.0
    base_g = 76.0 + 8.5 * weave + grain * 130.0
    base_b = 50.0 + 6.0 * weave + grain * 95.0

    rgb = np.stack([base_r, base_g, base_b], axis=-1)

    # Subtle darker reinforcement wrap seam bands along tube
    def x_to_u(x_m: float) -> float:
        return (x_m - (-0.40)) / (0.48 - (-0.40))

    for x0, x1, dark in ((-0.40, -0.355, 0.84), (-0.08, -0.055, 0.88), (0.435, 0.48, 0.86)):
        mask = (u_grid >= x_to_u(x0)) & (u_grid <= x_to_u(x1))
        rgb[np.broadcast_to(mask, (h, w))] *= dark

    # Signature bright-yellow M136 HEAT ordnance band (X = +0.228 .. +0.254 m)
    y_u0, y_u1 = x_to_u(0.226), x_to_u(0.256)
    yellow_mask = (u_grid >= y_u0) & (u_grid <= y_u1)
    yellow_col = np.array([232.0, 186.0, 32.0], dtype=np.float32)
    rgb[np.broadcast_to(yellow_mask, (h, w))] = yellow_col * (0.94 + 0.08 * weave[np.broadcast_to(yellow_mask, (h, w))][:, None])

    # Narrow dark framing collar right behind yellow band
    b_u0, b_u1 = x_to_u(0.214), x_to_u(0.225)
    dark_mask = (u_grid >= b_u0) & (u_grid <= b_u1)
    rgb[np.broadcast_to(dark_mask, (h, w))] *= 0.56

    img = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), mode="RGB")
    draw = ImageDraw.Draw(img)

    white = (232, 232, 224)
    soft_white = (212, 214, 206)
    yellow_ink = (232, 188, 42)

    def px(x_m: float) -> int:
        return int(round(x_to_u(x_m) * (w - 1)))

    # Draw crisp white military stencil blocks on BOTH left and right sides of the tube
    # V = 0.25 (right side) -> py ≈ 128; V = 0.75 (left side) -> py ≈ 384
    for cy in (int(h * 0.25), int(h * 0.75)):
        # 1. Rear danger / backblast stencil box (matching photos 2, 6, 8)
        rx0, rx1 = px(-0.345), px(-0.235)
        draw.rectangle([rx0, cy - 34, rx1, cy + 34], outline=white, width=3)
        draw.rectangle([rx0 + 6, cy - 26, rx0 + 44, cy + 26], fill=soft_white)
        draw.rectangle([rx0 + 11, cy - 20, rx0 + 39, cy + 20], fill=(64, 73, 49))
        # Warning chevron + stencil text lines
        draw.line([(rx0 + 16, cy - 12), (rx0 + 34, cy), (rx0 + 16, cy + 12)], fill=white, width=3)
        for row_i, y_off in enumerate((-22, -8, 6, 20)):
            bar_len = (54, 46, 52, 38)[row_i]
            draw.rectangle([rx0 + 52, cy + y_off - 3, min(rx1 - 6, rx0 + 52 + bar_len), cy + y_off + 3], fill=soft_white)

        # 2. Mid-body model designation block ("M136 AT4 84MM" stylized bold stencil marks)
        mx0, mx1 = px(-0.02), px(0.11)
        for y_off, frac in ((-18, 0.92), (-5, 0.78), (8, 0.86)):
            draw.rectangle([mx0, cy + y_off - 3, int(mx0 + (mx1 - mx0) * frac), cy + y_off + 3], fill=soft_white)

        # 3. Forward instruction stencil panel right ahead of yellow band (matching photos 3, 4, 8)
        fx0, fx1 = px(0.270), px(0.415)
        draw.rectangle([fx0, cy - 36, fx1, cy + 36], outline=soft_white, width=2)
        # Pictogram firing box
        draw.rectangle([fx0 + 8, cy - 28, fx0 + 52, cy + 28], outline=white, width=2)
        draw.line([(fx0 + 14, cy - 6), (fx0 + 46, cy - 6)], fill=white, width=4)
        draw.ellipse([fx0 + 20, cy - 18, fx0 + 32, cy - 6], fill=white)
        # 4 numbered instruction text bars
        for row_i, y_off in enumerate((-24, -9, 6, 21)):
            draw.rectangle([fx0 + 60, cy + y_off - 3, fx1 - 10 - (row_i % 2) * 14, cy + y_off + 3], fill=white)
        # Small yellow arrow & vertical muzzle code near front bumper
        draw.rectangle([px(0.425), cy - 22, px(0.433), cy + 22], fill=white)
        draw.polygon([(px(0.442), cy - 10), (px(0.456), cy), (px(0.442), cy + 10)], fill=yellow_ink)

    out_path = TEX_DIR / "T_AT4_Tube.png"
    img.save(out_path)
    return out_path


# =============================================================================
# Blender Mesh & Material Helpers
# =============================================================================

def clear_scene() -> None:
    bpy.ops.wm.read_factory_settings(use_empty=True)


def make_material(name: str, color, metallic: float = 0.0, roughness: float = 0.5, tex_path: Path | None = None):
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    bsdf = nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (*color, 1.0)
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness
    if tex_path is not None:
        img = bpy.data.images.load(str(tex_path), check_existing=True)
        img.pack()
        tex = nodes.new("ShaderNodeTexImage")
        tex.image = img
        links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    return mat


def link_obj(mesh_data, name: str, mat) -> bpy.types.Object:
    obj = bpy.data.objects.new(name, mesh_data)
    bpy.context.scene.collection.objects.link(obj)
    if mat is not None:
        obj.data.materials.append(mat)
    return obj


def add_lathe_x(
    name: str,
    profile_xr: list[tuple[float, float]],
    mat,
    segs: int = 32,
    y0: float = 0.0,
    z0: float = 0.0,
    uv_x_range: tuple[float, float] | None = None,
    cap_start: bool = True,
    cap_end: bool = True,
) -> bpy.types.Object:
    """Create a smooth surface of revolution along the X axis with clean cylindrical UVs."""
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")

    rings = []
    for x, r in profile_xr:
        ring = []
        for s in range(segs):
            ang = (s / segs) * math.tau
            # ang = 0 -> bottom (-Z), ang = pi/2 -> +Y, ang = pi -> +Z, ang = 3pi/2 -> -Y
            y = y0 + math.sin(ang) * r
            z = z0 - math.cos(ang) * r
            ring.append(bm.verts.new((x, y, z)))
        rings.append((x, ring))

    bm.verts.ensure_lookup_table()
    u_min, u_max = uv_x_range if uv_x_range else (profile_xr[0][0], profile_xr[-1][0])
    u_span = max(u_max - u_min, 1e-5)

    for i in range(len(rings) - 1):
        x0, r0 = rings[i]
        x1, r1 = rings[i + 1]
        u0 = max(0.0, min(1.0, (x0 - u_min) / u_span))
        u1 = max(0.0, min(1.0, (x1 - u_min) / u_span))
        for s in range(segs):
            sn = (s + 1) % segs
            v0 = s / segs
            v1 = (s + 1) / segs
            face = bm.faces.new((r0[s], r1[s], r1[sn], r0[sn]))
            face.smooth = True
            face.loops[0][uv_layer].uv = (u0, v0)
            face.loops[1][uv_layer].uv = (u1, v0)
            face.loops[2][uv_layer].uv = (u1, v1)
            face.loops[3][uv_layer].uv = (u0, v1)

    if cap_start and profile_xr[0][1] > 1e-5:
        f = bm.faces.new(list(reversed(rings[0][1])))
        f.smooth = False
    if cap_end and profile_xr[-1][1] > 1e-5:
        f = bm.faces.new(list(rings[-1][1]))
        f.smooth = False

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    return link_obj(me, name, mat)


def add_box(
    name: str,
    center: tuple[float, float, float],
    size: tuple[float, float, float],
    mat,
    bevel: float = 0.002,
    rot_deg: tuple[float, float, float] = (0.0, 0.0, 0.0),
) -> bpy.types.Object:
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=Vector(size), verts=bm.verts)
    if bevel > 0.0:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel, segments=2, affect="EDGES", clamp_overlap=True)
    rot_m = Euler([math.radians(a) for a in rot_deg], "XYZ").to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=Matrix.Translation(Vector(center)) @ rot_m, verts=bm.verts)
    for f in bm.faces:
        f.smooth = False
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    return link_obj(me, name, mat)


def add_cyl_pts(name: str, p0, p1, r0: float, r1: float | None, mat, segs: int = 16) -> bpy.types.Object:
    v0 = Vector(p0)
    v1 = Vector(p1)
    delta = v1 - v0
    length = delta.length
    if length < 1e-6:
        raise ValueError(f"Zero-length cylinder {name}")
    r_end = r0 if r1 is None else r1
    bm = bmesh.new()
    bmesh.ops.create_cone(
        bm,
        cap_ends=True,
        cap_tris=False,
        segments=segs,
        radius1=r0,
        radius2=r_end,
        depth=length,
    )
    quat = Vector((0.0, 0.0, 1.0)).rotation_difference(delta.normalized())
    mid = (v0 + v1) * 0.5
    bmesh.ops.transform(bm, matrix=Matrix.Translation(mid) @ quat.to_matrix().to_4x4(), verts=bm.verts)
    for f in bm.faces:
        f.smooth = len(f.verts) == 4
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    return link_obj(me, name, mat)


def add_strap_curve(name: str, pts: list[tuple[float, float, float]], width: float, thick: float, mat) -> bpy.types.Object:
    """Create a flat nylon sling strap ribbon passing cleanly through 3D points."""
    bm = bmesh.new()
    hw = width * 0.5
    ht = thick * 0.5
    rings = []
    for i, pt in enumerate(pts):
        p = Vector(pt)
        if i == 0:
            tangent = (Vector(pts[1]) - p).normalized()
        elif i == len(pts) - 1:
            tangent = (p - Vector(pts[i - 1])).normalized()
        else:
            tangent = (Vector(pts[i + 1]) - Vector(pts[i - 1])).normalized()
        side = Vector((0.0, 1.0, 0.0))
        normal = tangent.cross(side).normalized()
        v0 = bm.verts.new(p - side * hw - normal * ht)
        v1 = bm.verts.new(p + side * hw - normal * ht)
        v2 = bm.verts.new(p + side * hw + normal * ht)
        v3 = bm.verts.new(p - side * hw + normal * ht)
        rings.append((v0, v1, v2, v3))

    for i in range(len(rings) - 1):
        a = rings[i]
        b = rings[i + 1]
        for k in range(4):
            kn = (k + 1) % 4
            f = bm.faces.new((a[k], a[kn], b[kn], b[k]))
            f.smooth = False
    bm.faces.new(list(reversed(rings[0])))
    bm.faces.new(list(rings[-1]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    return link_obj(me, name, mat)


def join_all_meshes(final_name: str) -> bpy.types.Object:
    objs = [o for o in bpy.context.scene.collection.objects if o.type == "MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1:
        bpy.ops.object.join()
    joined = bpy.context.active_object
    joined.name = final_name
    joined.data.name = final_name
    return joined


def export_glb(obj: bpy.types.Object, dest: Path) -> tuple[int, int]:
    dest.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(
        filepath=str(dest),
        use_selection=True,
        export_format="GLB",
        export_apply=True,
        export_animations=False,
        export_materials="EXPORT",
    )
    tris = sum(len(p.vertices) - 2 for p in obj.data.polygons)
    return tris, len(obj.data.materials)


# =============================================================================
# Model 1: M136 AT4 Launcher Tube (SM_US_AT4)
# =============================================================================

def build_at4_launcher(tube_tex: Path) -> bpy.types.Object:
    """Build the 102.5 cm M136 AT4 disposable recoilless launcher."""
    m_tube = make_material("M_AT4_Fiberglass", (0.19, 0.22, 0.14), metallic=0.05, roughness=0.72, tex_path=tube_tex)
    m_olive = make_material("M_AT4_OliveHardware", (0.145, 0.172, 0.102), metallic=0.12, roughness=0.66)
    m_rubber = make_material("M_AT4_BlackRubber", (0.032, 0.034, 0.036), metallic=0.02, roughness=0.84)
    m_steel = make_material("M_AT4_DarkSteel", (0.095, 0.102, 0.108), metallic=0.72, roughness=0.38)
    m_bore = make_material("M_AT4_BoreDark", (0.012, 0.013, 0.014), metallic=0.05, roughness=0.92)
    m_red = make_material("M_AT4_RedTrigger", (0.64, 0.06, 0.05), metallic=0.05, roughness=0.45)
    m_sling = make_material("M_AT4_NylonSling", (0.042, 0.045, 0.042), metallic=0.0, roughness=0.92)

    # 1. Main olive fiberglass launch tube (X = -0.400 .. +0.478 m, OD = 8.9 cm)
    # UV mapped cleanly onto T_AT4_Tube.png (yellow band + white instruction stencils!)
    add_lathe_x(
        "AT4_MainTube",
        [
            (-0.400, 0.0455),
            (-0.360, 0.0455),
            (-0.355, 0.0445),
            (-0.078, 0.0445),
            (-0.072, 0.0462),
            (-0.058, 0.0462),
            (-0.052, 0.0445),
            (0.212, 0.0445),
            (0.218, 0.0458),
            (0.258, 0.0458),
            (0.264, 0.0445),
            (0.440, 0.0445),
            (0.446, 0.0465),
            (0.478, 0.0465),
        ],
        m_tube,
        segs=36,
        uv_x_range=(-0.40, 0.48),
        cap_start=False,
        cap_end=False,
    )

    # 2. Front shock-absorbing black rubber muzzle bumper ring (X = +0.476 .. +0.520 m)
    # Hollow open bore recessed deep inside so front-quarter views look authentic (Photo 4!)
    add_lathe_x(
        "AT4_FrontBumper",
        [
            (0.476, 0.0465),
            (0.482, 0.0585),
            (0.514, 0.0585),
            (0.520, 0.0545),
            (0.520, 0.0425),
            (0.512, 0.0415),
            (0.465, 0.0415),
        ],
        m_rubber,
        segs=32,
        cap_start=False,
        cap_end=False,
    )
    # Front bumper molded chamfer lugs (4 cardinal shock pads like Photo 4)
    for ang_deg in (0, 90, 180, 270):
        ang = math.radians(ang_deg)
        add_box(
            f"AT4_FrontLug_{ang_deg}",
            (0.498, math.sin(ang) * 0.056, math.cos(ang) * 0.056),
            (0.032, 0.022 if ang_deg in (0, 180) else 0.014, 0.014 if ang_deg in (0, 180) else 0.022),
            m_rubber,
            bevel=0.003,
        )
    # Deep dark hollow front bore wall & recessed inner plug
    add_lathe_x(
        "AT4_FrontBore",
        [(0.340, 0.0412), (0.472, 0.0412)],
        m_bore,
        segs=24,
        cap_start=True,
        cap_end=False,
    )

    # 3. Rear flared venturi cone & black rubber shock bumper (X = -0.505 .. -0.355 m)
    # Matches Photos 3, 4, 7, 8: tapered flared venturi + thick black rear shock ring!
    add_lathe_x(
        "AT4_RearVenturiFlare",
        [
            (-0.472, 0.0650),
            (-0.432, 0.0585),
            (-0.398, 0.0495),
            (-0.372, 0.0462),
        ],
        m_olive,
        segs=32,
        cap_start=False,
        cap_end=False,
    )
    add_lathe_x(
        "AT4_RearRubberBumper",
        [
            (-0.465, 0.0630),
            (-0.472, 0.0715),
            (-0.499, 0.0715),
            (-0.505, 0.0670),
            (-0.505, 0.0540),
            (-0.495, 0.0520),
            (-0.440, 0.0400),
        ],
        m_rubber,
        segs=32,
        cap_start=False,
        cap_end=False,
    )
    add_lathe_x(
        "AT4_RearVenturiThroat",
        [(-0.442, 0.0398), (-0.320, 0.0350)],
        m_bore,
        segs=24,
        cap_start=False,
        cap_end=True,
    )

    # 4. Top firing mechanism housing, cocking/firing rod, safety pin, & red trigger button (Photos 3, 4, 7, 8)
    # Firing rod tube running cleanly along upper-right spine
    add_cyl_pts("AT4_FiringRod", (-0.370, 0.020, 0.046), (0.145, 0.020, 0.052), 0.0095, 0.0095, m_olive, segs=14)
    add_box("AT4_FiringRodBracketRear", (-0.345, 0.016, 0.043), (0.028, 0.022, 0.024), m_olive, bevel=0.003)
    add_box("AT4_FiringRodBracketMid", (-0.080, 0.016, 0.045), (0.034, 0.024, 0.024), m_olive, bevel=0.003)

    # Central firing assembly block (right hand presses here: X = +0.10 .. +0.20 m)
    add_box("AT4_FiringMechanism", (0.155, 0.012, 0.053), (0.115, 0.044, 0.032), m_olive, bevel=0.004)
    # Cocking lever / transport safety bar on right side
    add_box("AT4_SafetyLever", (0.125, 0.036, 0.056), (0.058, 0.010, 0.014), m_steel, bevel=0.002)
    # Iconic red firing trigger button on top of mechanism
    add_cyl_pts("AT4_RedTriggerButton", (0.184, 0.014, 0.067), (0.184, 0.014, 0.079), 0.011, 0.010, m_red, segs=16)
    # Transport safety pin ring hanging neatly on right side (Photo 4)
    add_cyl_pts("AT4_SafetyPinStud", (-0.240, 0.042, 0.022), (-0.240, 0.058, 0.022), 0.004, 0.004, m_steel, segs=10)

    # 5. Flip-up iron sights & protective polymer housings (Photos 3, 4, 7, 8)
    # Rear sight housing (top-left of tube so soldier aligns eye easily!)
    add_box("AT4_RearSightHousing", (0.045, -0.012, 0.052), (0.115, 0.034, 0.028), m_olive, bevel=0.004)
    # Deployed pop-up rear peep sight blade
    add_box("AT4_RearSightPost", (0.058, -0.014, 0.081), (0.014, 0.022, 0.038), m_steel, bevel=0.002)
    add_box("AT4_RearSightHoodL", (0.058, -0.024, 0.090), (0.018, 0.005, 0.020), m_steel, bevel=0.001)
    add_box("AT4_RearSightHoodR", (0.058, -0.004, 0.090), (0.018, 0.005, 0.020), m_steel, bevel=0.001)

    # Front sight housing & raised front sight post (near muzzle X = +0.42 m)
    add_box("AT4_FrontSightHousing", (0.415, -0.008, 0.052), (0.092, 0.032, 0.026), m_olive, bevel=0.004)
    add_box("AT4_FrontSightBlade", (0.432, -0.014, 0.082), (0.012, 0.020, 0.036), m_steel, bevel=0.002)
    add_cyl_pts("AT4_FrontSightPin", (0.432, -0.014, 0.072), (0.432, -0.014, 0.096), 0.0028, 0.0022, m_steel, segs=10)

    # 6. Folding forward vertical handgrip (left hand grips here: X = +0.375 m, Z = -0.045..-0.145 m)
    add_box("AT4_FrontGripMount", (0.372, 0.0, -0.048), (0.058, 0.034, 0.022), m_olive, bevel=0.003)
    add_box("AT4_FrontGripBody", (0.374, 0.0, -0.102), (0.036, 0.030, 0.095), m_rubber, bevel=0.006, rot_deg=(0.0, 8.0, 0.0))
    # Subtle grip ribs
    for z_rib in (-0.074, -0.092, -0.110, -0.128):
        add_box(f"AT4_GripRib_{int(-z_rib*1000)}", (0.376, 0.0, z_rib), (0.039, 0.032, 0.005), m_olive, bevel=0.001, rot_deg=(0.0, 8.0, 0.0))

    # 7. Curved fold-down shoulder stop beneath tube (X = -0.02 m, rests against front of right shoulder)
    add_box("AT4_ShoulderStopHinge", (-0.018, 0.0, -0.048), (0.046, 0.042, 0.018), m_olive, bevel=0.003)
    add_box("AT4_ShoulderStopPad", (-0.024, 0.0, -0.088), (0.018, 0.068, 0.072), m_rubber, bevel=0.004, rot_deg=(0.0, -14.0, 0.0))

    # 8. Compact black nylon carry sling & metal swivels (hanging cleanly under tube, matching Photos 3 & 8)
    add_box("AT4_SlingRearBracket", (-0.335, 0.0, -0.048), (0.028, 0.024, 0.018), m_steel, bevel=0.002)
    add_box("AT4_SlingFrontBracket", (0.295, 0.0, -0.048), (0.028, 0.024, 0.018), m_steel, bevel=0.002)
    sling_pts = [
        (-0.335, 0.0, -0.055),
        (-0.260, 0.0, -0.105),
        (-0.120, 0.0, -0.126),
        (0.040, 0.0, -0.126),
        (0.185, 0.0, -0.106),
        (0.295, 0.0, -0.055),
    ]
    add_strap_curve("AT4_CarrySling", sling_pts, width=0.026, thick=0.004, mat=m_sling)

    return join_all_meshes("SM_US_AT4")


# =============================================================================
# Model 2: 84 mm Fin-Stabilized HEAT Projectile (SM_US_AT4_Rocket)
# =============================================================================

def build_at4_rocket() -> bpy.types.Object:
    """Build the 84 mm AT4 fin-stabilized HEAT projectile (48 cm length, +X nose)."""
    m_steel = make_material("M_AT4Rkt_Steel", (0.28, 0.30, 0.31), metallic=0.68, roughness=0.34)
    m_olive = make_material("M_AT4Rkt_Olive", (0.16, 0.19, 0.11), metallic=0.22, roughness=0.52)
    m_yellow = make_material("M_AT4Rkt_YellowBand", (0.88, 0.68, 0.06), metallic=0.08, roughness=0.42)
    m_copper = make_material("M_AT4Rkt_ProbeTip", (0.48, 0.32, 0.14), metallic=0.78, roughness=0.28)
    m_fin = make_material("M_AT4Rkt_Fins", (0.14, 0.15, 0.16), metallic=0.62, roughness=0.40)

    # Streamlined ogive nose & steel standoff probe (+0.075 .. +0.245 m)
    add_lathe_x(
        "AT4Rkt_NoseOgive",
        [
            (0.075, 0.0420),
            (0.125, 0.0390),
            (0.168, 0.0305),
            (0.205, 0.0175),
            (0.225, 0.0085),
        ],
        m_steel,
        segs=28,
        cap_start=True,
        cap_end=True,
    )
    add_lathe_x(
        "AT4Rkt_ProbeTip",
        [
            (0.222, 0.0082),
            (0.240, 0.0055),
            (0.248, 0.0018),
        ],
        m_copper,
        segs=20,
        cap_start=False,
        cap_end=True,
    )

    # High-visibility yellow HEAT ordnance band around warhead shoulder (+0.035 .. +0.078 m)
    add_lathe_x(
        "AT4Rkt_YellowBand",
        [(0.035, 0.0424), (0.078, 0.0424)],
        m_yellow,
        segs=28,
        cap_start=True,
        cap_end=True,
    )

    # Main olive-drab warhead body & tapered tail boom (-0.235 .. +0.036 m)
    add_lathe_x(
        "AT4Rkt_Body",
        [
            (-0.235, 0.0220),
            (-0.220, 0.0255),
            (-0.110, 0.0255),
            (-0.068, 0.0418),
            (0.036, 0.0418),
        ],
        m_olive,
        segs=28,
        cap_start=True,
        cap_end=True,
    )

    # 4 deployed canted rear stabilizing fins (clearly legible in flight!)
    for i in range(4):
        ang = i * (math.pi * 0.5) + math.pi * 0.25
        c = math.cos(ang)
        s = math.sin(ang)
        bm = bmesh.new()
        # Fin profile in local (x, radial, thickness)
        r_in = 0.021
        r_out = 0.062
        t = 0.0022
        pts_2d = [
            (-0.232, r_in),
            (-0.226, r_out),
            (-0.168, r_out * 0.94),
            (-0.135, r_in),
        ]
        # Build extruded thin fin plate rotated around X by ang
        verts_a = []
        verts_b = []
        for x, r in pts_2d:
            # Radial dir = (0, c, s), tangent dir = (0, -s, c)
            verts_a.append(bm.verts.new((x, c * r - s * t, s * r + c * t)))
            verts_b.append(bm.verts.new((x, c * r + s * t, s * r - c * t)))
        bm.faces.new(verts_a)
        bm.faces.new(list(reversed(verts_b)))
        n = len(pts_2d)
        for k in range(n):
            kn = (k + 1) % n
            bm.faces.new((verts_a[k], verts_a[kn], verts_b[kn], verts_b[k]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        me = bpy.data.meshes.new(f"AT4Rkt_Fin_{i}")
        bm.to_mesh(me)
        bm.free()
        link_obj(me, f"AT4Rkt_Fin_{i}", m_fin)

    return join_all_meshes("SM_US_AT4_Rocket")


# =============================================================================
# Cycles Multi-Angle Studio Review Renderer
# =============================================================================

def aim_camera(cam, target: tuple[float, float, float]) -> None:
    direction = Vector(target) - cam.location
    cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()


def setup_studio(samples: int = 24):
    scene = bpy.context.scene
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

    scene.render.resolution_x = 900
    scene.render.resolution_y = 540
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.view_settings.view_transform = "AgX"

    world = bpy.data.worlds.new("StudioWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes["Background"]
    bg.inputs["Color"].default_value = (0.18, 0.20, 0.23, 1.0)
    bg.inputs["Strength"].default_value = 0.75

    # Clean 3-point military studio lighting
    lights = [
        ("KeyLight", "AREA", (1.2, -1.6, 1.4), 140.0, (1.0, 0.97, 0.92), 1.4),
        ("FillLight", "AREA", (-1.1, 1.8, 0.9), 75.0, (0.86, 0.92, 1.0), 1.8),
        ("RimLight", "AREA", (-1.4, -0.8, 1.3), 90.0, (1.0, 0.98, 0.95), 1.2),
    ]
    for lname, ltype, loc, energy, col, sz in lights:
        ld = bpy.data.lights.new(lname, type=ltype)
        ld.energy = energy
        ld.color = col
        ld.size = sz
        lo = bpy.data.objects.new(lname, ld)
        scene.collection.objects.link(lo)
        lo.location = loc
        aim_camera(lo, (0.0, 0.0, 0.0))

    cam_data = bpy.data.cameras.new("StudioCam")
    cam_data.lens = 55.0
    cam = bpy.data.objects.new("StudioCam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam
    return scene, cam


def render_review_sheet(obj: bpy.types.Object, title: str, out_path: Path, cam_dist: float, samples: int) -> None:
    scene, cam = setup_studio(samples=samples)
    views = [
        ("right_side", (0.0, -cam_dist * 1.15, cam_dist * 0.10)),
        ("front_34", (cam_dist * 0.78, -cam_dist * 0.72, cam_dist * 0.34)),
        ("rear_34", (-cam_dist * 0.80, cam_dist * 0.72, cam_dist * 0.34)),
    ]
    panels = []
    for tag, loc in views:
        cam.location = loc
        aim_camera(cam, (0.0, 0.0, -0.01))
        p = out_path.parent / f"_{obj.name}_{tag}.png"
        scene.render.filepath = str(p)
        bpy.ops.render.render(write_still=True)
        panels.append(Image.open(p).convert("RGB"))
        p.unlink(missing_ok=True)

    # Compose 3-panel contact review sheet (top wide side profile, bottom 2 three-quarter views)
    pw, ph = panels[0].size
    header_h = 44
    sheet = Image.new("RGB", (pw * 2 + 12, ph + header_h + ph // 2 + 12), (22, 24, 28))
    top_w = pw * 2 + 12
    top_h = ph // 2
    # Actually place side profile across full top width (cropped vertically for clean framing)
    crop_y0 = int(ph * 0.18)
    crop_y1 = int(ph * 0.82)
    top_panel = panels[0].crop((0, crop_y0, pw, crop_y1)).resize((top_w, top_h), Image.Resampling.LANCZOS)
    sheet.paste(top_panel, (0, header_h))
    sheet.paste(panels[1], (0, header_h + top_h + 12))
    sheet.paste(panels[2], (pw + 12, header_h + top_h + 12))

    draw = ImageDraw.Draw(sheet)
    dims = obj.dimensions
    caption = (
        f"{title}  |  {dims.x*100:.1f} cm (L) x {dims.y*100:.1f} cm (W) x {dims.z*100:.1f} cm (H)  "
        "[Top: Right Profile (+X right)   Bottom-Left: Front 3/4   Bottom-Right: Rear 3/4 Venturi]"
    )
    draw.text((16, 14), caption, fill=(238, 240, 244))
    out_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_path)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--samples", type=int, default=20)
    parser.add_argument("--skip-render", action="store_true")
    args = parser.parse_args()

    ASSETS.mkdir(parents=True, exist_ok=True)
    REVIEW.mkdir(parents=True, exist_ok=True)
    bpy.context.preferences.filepaths.save_version = 0

    tube_tex = generate_at4_tube_texture()
    print(f"Generated AT4 texture: {tube_tex}", flush=True)

    # 1. Build & export SM_US_AT4 launcher tube
    clear_scene()
    launcher = build_at4_launcher(tube_tex)
    l_tris, l_mats = export_glb(launcher, ASSETS / "SM_US_AT4.glb")
    print(
        f"Exported SM_US_AT4.glb: {launcher.dimensions.x*100:.1f} x {launcher.dimensions.y*100:.1f} x {launcher.dimensions.z*100:.1f} cm "
        f"({l_tris} tris, {l_mats} mats)",
        flush=True,
    )
    if not args.skip_render:
        render_review_sheet(
            launcher,
            "SM_US_AT4 — M136 AT4 84mm Disposable Launcher",
            REVIEW / "SM_US_AT4_review.png",
            cam_dist=1.42,
            samples=args.samples,
        )
        print(f"Rendered {REVIEW / 'SM_US_AT4_review.png'}", flush=True)

    # 2. Build & export SM_US_AT4_Rocket projectile
    clear_scene()
    rocket = build_at4_rocket()
    r_tris, r_mats = export_glb(rocket, ASSETS / "SM_US_AT4_Rocket.glb")
    print(
        f"Exported SM_US_AT4_Rocket.glb: {rocket.dimensions.x*100:.1f} x {rocket.dimensions.y*100:.1f} x {rocket.dimensions.z*100:.1f} cm "
        f"({r_tris} tris, {r_mats} mats)",
        flush=True,
    )
    if not args.skip_render:
        render_review_sheet(
            rocket,
            "SM_US_AT4_Rocket — 84mm Fin-Stabilized HEAT Projectile",
            REVIEW / "SM_US_AT4_Rocket_review.png",
            cam_dist=0.72,
            samples=args.samples,
        )
        print(f"Rendered {REVIEW / 'SM_US_AT4_Rocket_review.png'}", flush=True)

    # 3. Save editable combined US_AT4.blend (launcher at origin, rocket offset cleanly in front for inspection)
    clear_scene()
    l_blend = build_at4_launcher(tube_tex)
    r_blend = build_at4_rocket()
    r_blend.location = (0.95, 0.0, 0.0)
    bpy.ops.wm.save_as_mainfile(filepath=str(ASSETS / "US_AT4.blend"))
    print(f"Saved editable blend: {ASSETS / 'US_AT4.blend'}", flush=True)


if __name__ == "__main__":
    main()
