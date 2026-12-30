"""Generate sniper bipod (folded + deployed) and biome-tintable ghillie/foliage GLB assets.

Run with the project's Blender Python interpreter:
  Intermediate\\ApacheArtPython\\Scripts\\python.exe Tools\\create_riverfront_sniper_ghillie.py

Exports 5 clean manifold single-mesh GLBs to SourceAssets/Riverfront/SniperEquipment/:
  - SM_Sniper_BipodFolded.glb
  - SM_Sniper_BipodDeployed.glb
  - SM_Sniper_GhillieHood.glb     (3 biome-tintable slots: M_Ghillie_Base, M_Ghillie_Scrim, M_Ghillie_Foliage)
  - SM_Sniper_GhillieCape.glb     (3 biome-tintable slots: M_Ghillie_Base, M_Ghillie_Scrim, M_Ghillie_Foliage)
  - SM_Sniper_RifleScrim.glb      (3 biome-tintable slots: M_Ghillie_Base, M_Ghillie_Scrim, M_Ghillie_Foliage)
"""

from __future__ import annotations

import argparse
import math
import random
import sys
from pathlib import Path

import bpy
import bmesh
from mathutils import Euler, Matrix, Vector
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "Tools"))
from riverfront_blender_qa import audit_bmesh_stats

ASSETS = ROOT / "SourceAssets/Riverfront/SniperEquipment"
REVIEW = ROOT / "ReferenceArchive/Riverfront/SniperEquipment/studio-reviews"


def clear_scene() -> None:
    bpy.ops.wm.read_factory_settings(use_empty=True)


def make_pbr_mat(
    name: str,
    color: tuple[float, float, float],
    metallic: float = 0.0,
    roughness: float = 0.85,
) -> bpy.types.Material:
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (*color, 1.0)
        bsdf.inputs["Metallic"].default_value = metallic
        bsdf.inputs["Roughness"].default_value = roughness
    return mat


def _finish(bm: bmesh.types.BMesh, name: str, mat: bpy.types.Material, smooth: bool = True) -> bpy.types.Object:
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    if smooth:
        mesh.polygons.foreach_set("use_smooth", [True] * len(mesh.polygons))
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    obj.data.materials.append(mat)
    return obj


def add_box(
    name: str,
    center: tuple[float, float, float],
    size: tuple[float, float, float],
    mat: bpy.types.Material,
    rot_deg: tuple[float, float, float] = (0.0, 0.0, 0.0),
    bevel: float = 0.002,
) -> bpy.types.Object:
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.transform(bm, matrix=Matrix.Diagonal((size[0], size[1], size[2], 1.0)), verts=bm.verts)
    if bevel > 0.0:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=min(bevel, min(size) * 0.25), segments=2, affect="EDGES", clamp_overlap=True)
    xf = Matrix.Translation(center) @ Euler([math.radians(a) for a in rot_deg], "XYZ").to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=xf, verts=bm.verts)
    return _finish(bm, name, mat, smooth=False)


def add_tube(
    name: str,
    p0: tuple[float, float, float],
    p1: tuple[float, float, float],
    r0: float,
    r1: float,
    mat: bpy.types.Material,
    segs: int = 12,
) -> bpy.types.Object:
    v0, v1 = Vector(p0), Vector(p1)
    delta = v1 - v0
    length = delta.length
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=segs, radius1=r0, radius2=r1, depth=length)
    rot = Vector((0.0, 0.0, 1.0)).rotation_difference(delta.normalized()).to_matrix().to_4x4()
    xf = Matrix.Translation((v0 + v1) * 0.5) @ rot
    bmesh.ops.transform(bm, matrix=xf, verts=bm.verts)
    return _finish(bm, name, mat, smooth=True)


def add_scrim_strip(
    name: str,
    root: tuple[float, float, float],
    length: float,
    width: float,
    thick: float,
    rot_deg: tuple[float, float, float],
    mat: bpy.types.Material,
    bend_deg: float = 14.0,
) -> bpy.types.Object:
    """Create a closed tapered cloth/burlap strip hanging downward (-Z) from root."""
    bm = bmesh.new()
    # 3 cross-sections along -Z: root -> mid (bent slightly outward +X) -> pointed tip
    bend_rad = math.radians(bend_deg)
    sections = [
        (0.0, 0.0, width * 0.5, thick * 0.5),
        (-length * 0.52, math.sin(bend_rad) * length * 0.18, width * 0.44, thick * 0.45),
        (-length, math.sin(bend_rad) * length * 0.42, width * 0.14, thick * 0.25),
    ]
    rings = []
    for z, x_off, hw, ht in sections:
        ring = [
            bm.verts.new((x_off - ht, -hw, z)),
            bm.verts.new((x_off + ht, -hw, z)),
            bm.verts.new((x_off + ht, +hw, z)),
            bm.verts.new((x_off - ht, +hw, z)),
        ]
        rings.append(ring)
    for r_idx in range(len(rings) - 1):
        r0, r1 = rings[r_idx], rings[r_idx + 1]
        for k in range(4):
            kn = (k + 1) % 4
            bm.faces.new((r0[k], r0[kn], r1[kn], r1[k]))
    bm.faces.new((rings[0][3], rings[0][2], rings[0][1], rings[0][0]))
    bm.faces.new((rings[-1][0], rings[-1][1], rings[-1][2], rings[-1][3]))

    xf = Matrix.Translation(root) @ Euler([math.radians(a) for a in rot_deg], "XYZ").to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=xf, verts=bm.verts)
    return _finish(bm, name, mat, smooth=False)


def add_foliage_sprig(
    name: str,
    root: tuple[float, float, float],
    scale: float,
    rot_deg: tuple[float, float, float],
    mat: bpy.types.Material,
) -> bpy.types.Object:
    """Create a closed 3-blade sculpted foliage sprig (curved diamond leaf blades)."""
    bm = bmesh.new()
    blade_specs = [
        (0.0, 0.0, 0.0, 1.0),
        (26.0, 18.0, 52.0, 0.82),
        (28.0, -16.0, -48.0, 0.78),
    ]
    for pitch, roll, yaw, s in blade_specs:
        L = 0.082 * scale * s
        W = 0.022 * scale * s
        T = 0.0042 * scale * s
        # Diamond cross-section leaf with 3 rings along +Z, arched forward (+X)
        v_base = bm.verts.new((0.0, 0.0, 0.0))
        r1 = [
            bm.verts.new((0.004 * scale, -W * 0.72, L * 0.32)),
            bm.verts.new((0.004 * scale + T, 0.0, L * 0.32)),
            bm.verts.new((0.004 * scale, +W * 0.72, L * 0.32)),
            bm.verts.new((0.004 * scale - T, 0.0, L * 0.32)),
        ]
        r2 = [
            bm.verts.new((0.015 * scale, -W * 0.48, L * 0.68)),
            bm.verts.new((0.015 * scale + T * 0.75, 0.0, L * 0.68)),
            bm.verts.new((0.015 * scale, +W * 0.48, L * 0.68)),
            bm.verts.new((0.015 * scale - T * 0.75, 0.0, L * 0.68)),
        ]
        v_tip = bm.verts.new((0.028 * scale, 0.0, L))
        verts = [v_base, *r1, *r2, v_tip]
        for k in range(4):
            kn = (k + 1) % 4
            bm.faces.new((v_base, r1[kn], r1[k]))
            bm.faces.new((r1[k], r1[kn], r2[kn], r2[k]))
            bm.faces.new((r2[k], r2[kn], v_tip))
        b_rot = Euler([math.radians(a) for a in (roll, pitch, yaw)], "XYZ").to_matrix().to_4x4()
        bmesh.ops.transform(bm, matrix=b_rot, verts=verts)

    xf = Matrix.Translation(root) @ Euler([math.radians(a) for a in rot_deg], "XYZ").to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=xf, verts=bm.verts)
    return _finish(bm, name, mat, smooth=False)


def join_all(name: str, max_tris: int = 6000) -> bpy.types.Object:
    objs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1:
        bpy.ops.object.join()
    joined = bpy.context.active_object
    joined.name = name
    joined.data.name = name
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bm = bmesh.new()
    bm.from_mesh(joined.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.00015)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    audit_bmesh_stats(bm, name, max_tris=max_tris)
    bm.to_mesh(joined.data)
    bm.free()
    joined.data.update()
    return joined


def export_glb(obj: bpy.types.Object, path: Path) -> tuple[int, int]:
    path.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(
        filepath=str(path),
        export_format="GLB",
        use_selection=True,
        export_apply=True,
        export_materials="EXPORT",
    )
    tris = sum(max(0, len(p.vertices) - 2) for p in obj.data.polygons)
    return tris, len(obj.data.materials)


def make_ghillie_mats() -> tuple[bpy.types.Material, bpy.types.Material, bpy.types.Material]:
    """Exact 3 slot names overridden per biome in Unreal (Woodland vs Arid Afghan)."""
    m_base = make_pbr_mat("M_Ghillie_Base", (0.21, 0.25, 0.15), roughness=0.92)
    m_scrim = make_pbr_mat("M_Ghillie_Scrim", (0.29, 0.27, 0.17), roughness=0.95)
    m_foliage = make_pbr_mat("M_Ghillie_Foliage", (0.14, 0.24, 0.10), roughness=0.84)
    return m_base, m_scrim, m_foliage


# =============================================================================
# 1. Folded Harris-Style Bipod (SM_Sniper_BipodFolded)
# =============================================================================

def build_bipod_folded() -> bpy.types.Object:
    m_steel = make_pbr_mat("M_Bipod_Steel", (0.09, 0.10, 0.11), metallic=0.80, roughness=0.38)
    m_rubber = make_pbr_mat("M_Bipod_Rubber", (0.04, 0.042, 0.045), metallic=0.0, roughness=0.84)

    add_box("Clamp", (0.0, 0.0, -0.008), (0.044, 0.038, 0.020), m_steel, bevel=0.002)
    add_box("CrossPivot", (0.012, 0.0, -0.020), (0.024, 0.056, 0.014), m_steel, bevel=0.002)
    for sign, tag in ((-1.0, "L"), (1.0, "R")):
        y = sign * 0.026
        add_tube(f"Leg_{tag}", (0.008, y, -0.020), (0.195, y, -0.020), 0.0075, 0.0065, m_steel, segs=12)
        add_tube(f"Spring_{tag}", (0.012, y * 0.72, -0.010), (0.115, y * 0.92, -0.014), 0.0042, 0.0042, m_steel, segs=10)
        add_tube(f"Foot_{tag}", (0.192, y, -0.020), (0.214, y, -0.020), 0.011, 0.0105, m_rubber, segs=12)
    return join_all("SM_Sniper_BipodFolded", max_tris=2000)


# =============================================================================
# 2. Deployed Harris-Style Bipod (SM_Sniper_BipodDeployed)
# =============================================================================

def build_bipod_deployed() -> bpy.types.Object:
    m_steel = make_pbr_mat("M_Bipod_Steel", (0.09, 0.10, 0.11), metallic=0.80, roughness=0.38)
    m_inner = make_pbr_mat("M_Bipod_InnerSteel", (0.16, 0.17, 0.18), metallic=0.85, roughness=0.32)
    m_rubber = make_pbr_mat("M_Bipod_Rubber", (0.04, 0.042, 0.045), metallic=0.0, roughness=0.86)

    add_box("Clamp", (0.0, 0.0, -0.008), (0.046, 0.040, 0.020), m_steel, bevel=0.002)
    add_box("SwivelCradle", (0.006, 0.0, -0.022), (0.030, 0.058, 0.018), m_steel, bevel=0.002)
    for sign, tag in ((-1.0, "L"), (1.0, "R")):
        top = (0.008, sign * 0.025, -0.022)
        mid = (0.026, sign * 0.082, -0.145)
        bot = (0.036, sign * 0.118, -0.228)
        foot_bot = (0.038, sign * 0.122, -0.244)
        add_tube(f"UpperLeg_{tag}", top, mid, 0.0082, 0.0076, m_steel, segs=12)
        add_tube(f"LowerLeg_{tag}", mid, bot, 0.0062, 0.0058, m_inner, segs=12)
        # Locking collar & return tension spring
        add_tube(f"Collar_{tag}", (0.023, sign * 0.074, -0.132), (0.028, sign * 0.088, -0.156), 0.0105, 0.0105, m_steel, segs=12)
        add_tube(f"Spring_{tag}", (0.010, sign * 0.016, -0.016), (0.022, sign * 0.064, -0.105), 0.0044, 0.0044, m_inner, segs=10)
        # Angled rubber ground pod foot
        add_tube(f"RubberFoot_{tag}", bot, foot_bot, 0.0125, 0.0145, m_rubber, segs=12)
    return join_all("SM_Sniper_BipodDeployed", max_tris=2500)


def add_organic_cloth_shell(
    name: str,
    grid_pts: list[list[Vector]],
    thickness: float,
    mat: bpy.types.Material,
) -> bpy.types.Object:
    """Build a closed, smooth, manifold organic draped cloth shell from a 2D surface grid (rows x cols)."""
    bm = bmesh.new()
    rows = len(grid_pts)
    cols = len(grid_pts[0])
    outer = [[bm.verts.new(grid_pts[r][c]) for c in range(cols)] for r in range(rows)]
    # Compute smooth per-vertex normals from neighbors and offset inward to create solid thickness
    inner = [[None] * cols for _ in range(rows)]
    for r in range(rows):
        for c in range(cols):
            p = grid_pts[r][c]
            pu = grid_pts[min(r + 1, rows - 1)][c] - grid_pts[max(r - 1, 0)][c]
            pv = grid_pts[r][min(c + 1, cols - 1)] - grid_pts[r][max(c - 1, 0)]
            n = pu.cross(pv)
            if n.length < 1e-6:
                n = Vector((0.0, 0.0, 1.0))
            else:
                n.normalize()
            inner[r][c] = bm.verts.new(p - n * thickness)

    for r in range(rows - 1):
        for c in range(cols - 1):
            bm.faces.new((outer[r][c], outer[r + 1][c], outer[r + 1][c + 1], outer[r][c + 1]))
            bm.faces.new((inner[r][c], inner[r][c + 1], inner[r + 1][c + 1], inner[r + 1][c]))
    # Stitch all 4 perimeter edges closed so boundary_edges == 0
    for c in range(cols - 1):
        bm.faces.new((outer[0][c], outer[0][c + 1], inner[0][c + 1], inner[0][c]))
        bm.faces.new((outer[rows - 1][c + 1], outer[rows - 1][c], inner[rows - 1][c], inner[rows - 1][c + 1]))
    for r in range(rows - 1):
        bm.faces.new((outer[r + 1][0], outer[r][0], inner[r][0], inner[r + 1][0]))
        bm.faces.new((outer[r][cols - 1], outer[r + 1][cols - 1], inner[r + 1][cols - 1], inner[r][cols - 1]))

    return _finish(bm, name, mat, smooth=True)


# =============================================================================
# 3. Sculpted Sniper Ghillie Viper-Hood (SM_Sniper_GhillieHood)
# =============================================================================

def build_ghillie_hood() -> bpy.types.Object:
    m_base, m_scrim, m_foliage = make_ghillie_mats()
    rng = random.Random(4051)

    # Rounded organic draped sniper viper-hood shell wrapping top, sides & rear of helmet (leaves face +X open!)
    rows, cols = 10, 18
    grid: list[list[Vector]] = []
    for r in range(rows):
        u = r / (rows - 1)  # 0 = crown top, 1 = lower neck/cheek hem
        phi = math.radians(10.0 + u * 102.0)  # polar angle from +Z
        row_pts: list[Vector] = []
        for c in range(cols):
            v = c / (cols - 1)
            # Azimuth spans +38 deg -> +322 deg (leaving 76-deg face opening centered at +X = 0 deg)
            # Near the crown (u < 0.35), close further forward to form a low overhanging sniper brow!
            face_half_deg = 12.0 + 34.0 * min(1.0, u / 0.45)
            az = math.radians(face_half_deg + v * (360.0 - 2.0 * face_half_deg))
            ripple = 0.008 * math.sin(az * 5.0 + u * 6.0) + 0.006 * math.cos(az * 3.0 - u * 4.5)
            rx = 0.140 + 0.018 * u + ripple
            ry = 0.136 + 0.015 * u + ripple
            rz = 0.135 + 0.010 * (1.0 - u)
            x = -0.015 + math.sin(phi) * math.cos(az) * rx
            y = math.sin(phi) * math.sin(az) * ry
            # Drape back hem slightly lower over neck/collar
            back_drop = max(0.0, -math.cos(az)) * (0.045 * u * u)
            z = 0.135 + math.cos(phi) * rz - back_drop
            row_pts.append(Vector((x, y, z)))
        grid.append(row_pts)
    add_organic_cloth_shell("HoodShell", grid, thickness=0.012, mat=m_base)

    # Rounded crown cap to seal top pole seamlessly
    cap_bm = bmesh.new()
    bmesh.ops.create_icosphere(cap_bm, subdivisions=2, radius=0.055)
    bmesh.ops.transform(cap_bm, matrix=Matrix.Translation((-0.015, 0.0, 0.242)) @ Matrix.Diagonal((1.4, 1.3, 0.45, 1.0)), verts=cap_bm.verts)
    _finish(cap_bm, "HoodCrown", m_base, smooth=True)

    # 38 layered tattered burlap/jute scrim strips hugging the rounded hood contour
    for i in range(38):
        angle_deg = -168.0 + (336.0 * i / 37.0) + rng.uniform(-5.0, 5.0)
        is_brow = abs(angle_deg) < 46.0
        rad = math.radians(angle_deg)
        tier = (i % 3)
        z = rng.uniform(0.215, 0.242) if is_brow else (0.145 + tier * 0.042 + rng.uniform(-0.01, 0.01))
        r = (0.125 if tier == 2 else 0.142) if not is_brow else rng.uniform(0.122, 0.138)
        x = math.cos(rad) * r - 0.016
        y = math.sin(rad) * r
        length = rng.uniform(0.042, 0.068) if is_brow else rng.uniform(0.085, 0.155)
        width = rng.uniform(0.022, 0.038)
        mat = m_scrim if (i % 3 != 0) else m_base
        add_scrim_strip(
            f"HoodScrim_{i:02d}",
            (x, y, z),
            length=length,
            width=width,
            thick=0.005,
            rot_deg=(rng.uniform(-12.0, 12.0), rng.uniform(-12.0, 12.0), angle_deg),
            mat=mat,
            bend_deg=rng.uniform(14.0, 28.0),
        )

    # 28 sculpted multi-blade foliage/brush sprigs organically crowning the hood
    for i in range(28):
        angle_deg = rng.uniform(-178.0, 178.0)
        rad = math.radians(angle_deg)
        elev = rng.uniform(0.175, 0.258)
        r = rng.uniform(0.035, 0.128) if elev > 0.232 else rng.uniform(0.122, 0.145)
        if abs(angle_deg) < 40.0 and elev < 0.218:
            elev = 0.228
        x = math.cos(rad) * r - 0.014
        y = math.sin(rad) * r
        pitch = rng.uniform(24.0, 66.0) if elev < 0.23 else rng.uniform(10.0, 42.0)
        add_foliage_sprig(
            f"HoodLeaf_{i:02d}",
            (x, y, elev),
            scale=rng.uniform(0.75, 1.15),
            rot_deg=(rng.uniform(-18.0, 18.0), pitch, angle_deg),
            mat=m_foliage,
        )

    return join_all("SM_Sniper_GhillieHood", max_tris=6500)


# =============================================================================
# 4. Sculpted Sniper Viper-Hood Shoulder Cape (SM_Sniper_GhillieCape)
# =============================================================================

def build_ghillie_cape() -> bpy.types.Object:
    m_base, m_scrim, m_foliage = make_ghillie_mats()
    rng = random.Random(7182)

    # Smooth curved organic poncho / viper-hood shoulder shroud wrapping neck, shoulders & upper back
    # Leaves front chest (-58..+58 deg around +X) open so rifle/optics never clip!
    rows, cols = 10, 18
    grid: list[list[Vector]] = []
    for r in range(rows):
        u = r / (rows - 1)  # 0 = neck collar, 1 = lower back / upper-arm hem
        row_pts: list[Vector] = []
        for c in range(cols):
            v = c / (cols - 1)
            az = math.radians(58.0 + v * 244.0)  # wraps left shoulder -> back -> right shoulder
            cos_a, sin_a = math.cos(az), math.sin(az)
            ripple = 0.009 * math.sin(az * 6.0 + u * 5.0) + 0.007 * math.cos(az * 4.0 - u * 3.5)
            # Shoulder radius widens smoothly from neck collar (0.125 m) out over shoulders (0.28 m)
            shoulder_curve = math.sin(u * math.pi * 0.62)
            rad_y = 0.130 + 0.150 * shoulder_curve + ripple
            rad_x = 0.115 + 0.095 * shoulder_curve + ripple
            x = -0.025 + cos_a * rad_x
            y = sin_a * rad_y
            # Back hangs down to Z = 0.12 m; sides drape gracefully to upper arm Z = 0.30 m
            back_factor = max(0.0, -cos_a)
            drop = (0.17 + 0.20 * back_factor) * (u ** 1.15)
            z = 0.505 - drop + 0.006 * math.sin(az * 5.0) * u
            row_pts.append(Vector((x, y, z)))
        grid.append(row_pts)
    add_organic_cloth_shell("CapeShell", grid, thickness=0.013, mat=m_base)

    # 44 tattered burlap/jute scrim strips cascading organically over shoulders & back
    for i in range(44):
        az_deg = 64.0 + (232.0 * i / 43.0) + rng.uniform(-4.0, 4.0)
        az = math.radians(az_deg)
        u = rng.uniform(0.22, 0.86)
        shoulder_curve = math.sin(u * math.pi * 0.62)
        rad_y = 0.135 + 0.152 * shoulder_curve
        rad_x = 0.120 + 0.096 * shoulder_curve
        x = -0.025 + math.cos(az) * rad_x
        y = math.sin(az) * rad_y
        back_factor = max(0.0, -math.cos(az))
        z = 0.502 - (0.17 + 0.20 * back_factor) * (u ** 1.15)
        mat = m_scrim if (i % 3 != 0) else m_base
        add_scrim_strip(
            f"CapeScrim_{i:02d}",
            (x, y, z),
            length=rng.uniform(0.105, 0.185),
            width=rng.uniform(0.026, 0.046),
            thick=0.006,
            rot_deg=(rng.uniform(-12.0, 12.0), rng.uniform(-10.0, 12.0), az_deg),
            mat=mat,
            bend_deg=rng.uniform(14.0, 28.0),
        )

    # 34 sculpted foliage sprigs breaking up the shoulders & back silhouette
    for i in range(34):
        az_deg = rng.uniform(62.0, 298.0)
        az = math.radians(az_deg)
        u = rng.uniform(0.14, 0.82)
        shoulder_curve = math.sin(u * math.pi * 0.62)
        rad_y = 0.134 + 0.150 * shoulder_curve
        rad_x = 0.118 + 0.095 * shoulder_curve
        x = -0.025 + math.cos(az) * rad_x
        y = math.sin(az) * rad_y
        back_factor = max(0.0, -math.cos(az))
        z = 0.504 - (0.16 + 0.19 * back_factor) * (u ** 1.15)
        pitch = rng.uniform(18.0, 56.0) if u < 0.45 else rng.uniform(42.0, 74.0)
        add_foliage_sprig(
            f"CapeLeaf_{i:02d}",
            (x, y, z),
            scale=rng.uniform(0.92, 1.38),
            rot_deg=(rng.uniform(-16.0, 16.0), pitch, az_deg),
            mat=m_foliage,
        )

    return join_all("SM_Sniper_GhillieCape", max_tris=7500)


# =============================================================================
# 5. Sculpted Sniper Rifle Camo Scrim Wrap (SM_Sniper_RifleScrim)
# =============================================================================

def build_rifle_scrim() -> bpy.types.Object:
    m_base, m_scrim, m_foliage = make_ghillie_mats()
    rng = random.Random(9033)

    # Tapered organic burlap wrap bands around forend/barrel (+0.15..+0.55 m) and scope tube (-0.04..+0.19 m)
    for idx, (x0, x1, z, r0, r1) in enumerate([
        (0.14, 0.24, 0.008, 0.027, 0.024),
        (0.27, 0.39, 0.012, 0.023, 0.019),
        (0.41, 0.54, 0.012, 0.020, 0.017),
        (-0.04, 0.06, 0.068, 0.022, 0.024),
        (0.08, 0.19, 0.068, 0.026, 0.031),
    ]):
        add_tube(f"Wrap_{idx}", (x0, 0.0, z), (x1, 0.0, z), r0, r1, m_base if idx % 2 == 0 else m_scrim, segs=12)

    # 20 hanging burlap strips along barrel & scope breaking linear gun outline
    for i in range(20):
        on_scope = i >= 12
        x = rng.uniform(-0.03, 0.18) if on_scope else rng.uniform(0.15, 0.55)
        side = -1.0 if (i % 2 == 0) else 1.0
        y = side * (0.025 if on_scope else 0.018)
        z = (0.070 if on_scope else 0.016)
        add_scrim_strip(
            f"RifleStrip_{i:02d}",
            (x, y, z),
            length=rng.uniform(0.055, 0.115),
            width=rng.uniform(0.016, 0.028),
            thick=0.004,
            rot_deg=(rng.uniform(-16.0, 16.0), rng.uniform(-14.0, 14.0), side * 90.0 + rng.uniform(-28.0, 28.0)),
            mat=m_scrim if i % 2 == 0 else m_base,
            bend_deg=rng.uniform(16.0, 32.0),
        )

    # 12 small foliage wisps tied onto scope/barrel
    for i in range(12):
        x = rng.uniform(0.00, 0.52)
        side = -1.0 if (i % 2 == 0) else 1.0
        on_scope = x < 0.20
        z = 0.084 if on_scope else 0.022
        add_foliage_sprig(
            f"RifleLeaf_{i:02d}",
            (x, side * 0.016, z),
            scale=rng.uniform(0.55, 0.90),
            rot_deg=(rng.uniform(-22.0, 22.0), rng.uniform(18.0, 58.0), side * 75.0 + rng.uniform(-24.0, 24.0)),
            mat=m_foliage,
        )

    return join_all("SM_Sniper_RifleScrim", max_tris=4000)


# =============================================================================
# 6. US Leupold Spotting-Scope Tripods (Prone Low + Kneeling Tall)
# =============================================================================

def _build_scope_tripod(name: str, leg_drop: float, leg_spread: float, add_mid_brace: bool, max_tris: int) -> bpy.types.Object:
    m_head = make_pbr_mat("M_Tripod_Head", (0.06, 0.065, 0.07), metallic=0.72, roughness=0.38)
    m_leg = make_pbr_mat("M_Tripod_Carbon", (0.05, 0.052, 0.055), metallic=0.18, roughness=0.58)
    m_rubber = make_pbr_mat("M_Tripod_Rubber", (0.035, 0.035, 0.04), metallic=0.0, roughness=0.88)

    # Quick-release mounting plate, heavy ball/pan-tilt head, adjustment handle, and center column
    add_box("QRPlate", (0.0, 0.0, -0.008), (0.066, 0.048, 0.016), m_head, bevel=0.002)
    add_tube("PanHead", (0.0, 0.0, -0.012), (0.0, 0.0, -0.052), 0.026, 0.024, m_head, segs=16)
    add_tube("PanHandle", (-0.015, 0.0, -0.036), (-0.110, 0.014, -0.056), 0.006, 0.008, m_rubber, segs=10)
    add_tube("ApexHub", (0.0, 0.0, -0.048), (0.0, 0.0, -0.082), 0.032, 0.030, m_head, segs=16)

    # 3 evenly spaced heavy matte-black tactical tripod legs (1 forward +X, 2 rear-left & rear-right)
    leg_angles = (0.0, 120.0, 240.0)
    mid_z = -0.078 - (leg_drop - 0.078) * 0.50
    for idx, deg in enumerate(leg_angles):
        rad = math.radians(deg)
        ca, sa = math.cos(rad), math.sin(rad)
        p_top = (ca * 0.028, sa * 0.028, -0.072)
        p_grip_end = (ca * (0.028 + leg_spread * 0.36), sa * (0.028 + leg_spread * 0.36), -0.072 - (leg_drop - 0.072) * 0.36)
        p_mid = (ca * (0.028 + leg_spread * 0.54), sa * (0.028 + leg_spread * 0.54), mid_z)
        p_bot = (ca * (0.028 + leg_spread), sa * (0.028 + leg_spread), -leg_drop + 0.020)
        p_foot = (ca * (0.028 + leg_spread * 1.03), sa * (0.028 + leg_spread * 1.03), -leg_drop)
        add_tube(f"UpperLeg_{idx}", p_top, p_mid, 0.0145, 0.0132, m_leg, segs=12)
        if add_mid_brace:
            # Padded foam leg sleeve like USMC tactical tripods (Photos 3, 4, 5)
            add_tube(f"FoamGrip_{idx}", p_top, p_grip_end, 0.0175, 0.0170, m_rubber, segs=12)
        add_tube(f"LockCollar_{idx}",
                 (p_mid[0] * 0.96, p_mid[1] * 0.96, p_mid[2] + 0.015),
                 (p_mid[0] * 1.04, p_mid[1] * 1.04, p_mid[2] - 0.015),
                 0.017, 0.017, m_head, segs=12)
        add_tube(f"LowerLeg_{idx}", p_mid, p_bot, 0.0110, 0.0098, m_head, segs=12)
        add_tube(f"Foot_{idx}", p_bot, p_foot, 0.015, 0.0175, m_rubber, segs=12)

    if add_mid_brace:
        add_tube("CenterColumn", (0.0, 0.0, -0.078), (0.0, 0.0, -0.22), 0.016, 0.015, m_head, segs=14)

    return join_all(name, max_tris=max_tris)


def build_scope_tripod_prone() -> bpy.types.Object:
    return _build_scope_tripod("SM_US_ScopeTripodProne", leg_drop=0.23, leg_spread=0.19, add_mid_brace=False, max_tris=2400)


def build_scope_tripod_kneel() -> bpy.types.Object:
    # Tall matte-black tactical tripod sized to plant flush on Z=0 while US Spotter sits behind Leupold scope (~75 cm)
    return _build_scope_tripod("SM_US_ScopeTripodKneel", leg_drop=0.75, leg_spread=0.36, add_mid_brace=True, max_tris=3200)


# =============================================================================
# Studio Contact Sheet Render (Cycles CPU)
# =============================================================================

def render_studio_pair(obj: bpy.types.Object, out_prefix: Path, samples: int = 12) -> list[Path]:
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = samples
    scene.cycles.use_denoising = False
    scene.render.resolution_x = 560
    scene.render.resolution_y = 380
    scene.render.image_settings.file_format = "PNG"

    world = bpy.data.worlds.new("StudioWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.14, 0.16, 0.18, 1.0)
        bg.inputs["Strength"].default_value = 0.75

    bb = [obj.matrix_world @ Vector(c) for c in obj.bound_box]
    min_v = Vector((min(p.x for p in bb), min(p.y for p in bb), min(p.z for p in bb)))
    max_v = Vector((max(p.x for p in bb), max(p.y for p in bb), max(p.z for p in bb)))
    center = (min_v + max_v) * 0.5
    extent = max((max_v - min_v).length, 0.15)

    for lname, loc, energy, size in (
        ("Key", (center.x + extent * 1.4, center.y - extent * 1.6, center.z + extent * 1.4), 120.0 * extent * extent, extent * 1.1),
        ("Fill", (center.x - extent * 1.5, center.y + extent * 1.5, center.z + extent * 0.8), 55.0 * extent * extent, extent * 1.4),
        ("Rim", (center.x - extent * 0.8, center.y - extent * 1.4, center.z + extent * 1.6), 75.0 * extent * extent, extent * 0.9),
    ):
        ldata = bpy.data.lights.new(lname, type="AREA")
        ldata.energy = energy
        ldata.size = size
        lobj = bpy.data.objects.new(lname, ldata)
        bpy.context.collection.objects.link(lobj)
        lobj.location = loc
        lobj.rotation_euler = (center - Vector(loc)).to_track_quat("-Z", "Y").to_euler()

    cdata = bpy.data.cameras.new("Cam")
    cdata.lens = 50.0
    cobj = bpy.data.objects.new("Cam", cdata)
    bpy.context.collection.objects.link(cobj)
    scene.camera = cobj

    views = [
        ("side", Vector((center.x + extent * 0.15, center.y - extent * 1.55, center.z + extent * 0.22))),
        ("three_quarter", Vector((center.x + extent * 1.18, center.y - extent * 1.12, center.z + extent * 0.58))),
    ]
    out_paths: list[Path] = []
    for tag, cam_loc in views:
        cobj.location = cam_loc
        cobj.rotation_euler = (center - cam_loc).to_track_quat("-Z", "Y").to_euler()
        p = out_prefix.parent / f"_{out_prefix.name}_{tag}.png"
        scene.render.filepath = str(p)
        bpy.ops.render.render(write_still=True)
        out_paths.append(p)
    return out_paths


def build_contact_sheet(tiles: list[tuple[str, Path]], out_path: Path) -> None:
    cols = 2
    rows = (len(tiles) + 1) // 2
    tw, th = 560, 380
    pad = 12
    sheet = Image.new("RGB", (cols * tw + (cols + 1) * pad, rows * th + (rows + 1) * pad), (18, 22, 26))
    draw = ImageDraw.Draw(sheet)
    for idx, (label, path) in enumerate(tiles):
        r, c = divmod(idx, cols)
        x = pad + c * (tw + pad)
        y = pad + r * (th + pad)
        img = Image.open(path).convert("RGB").resize((tw, th))
        sheet.paste(img, (x, y))
        draw.rectangle([x + 6, y + 6, x + 310, y + 30], fill=(10, 14, 18))
        draw.text((x + 12, y + 12), label, fill=(230, 240, 232))
    out_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_path, quality=92)
    for _, path in tiles:
        if path.exists():
            path.unlink()


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--samples", type=int, default=12)
    parser.add_argument("--skip-render", action="store_true")
    args = parser.parse_args()

    builders = [
        ("SM_Sniper_BipodFolded", build_bipod_folded),
        ("SM_Sniper_BipodDeployed", build_bipod_deployed),
        ("SM_Sniper_GhillieHood", build_ghillie_hood),
        ("SM_Sniper_GhillieCape", build_ghillie_cape),
        ("SM_Sniper_RifleScrim", build_rifle_scrim),
        ("SM_US_ScopeTripodProne", build_scope_tripod_prone),
        ("SM_US_ScopeTripodKneel", build_scope_tripod_kneel),
    ]
    tiles: list[tuple[str, Path]] = []
    REVIEW.mkdir(parents=True, exist_ok=True)
    for name, fn in builders:
        clear_scene()
        obj = fn()
        glb = ASSETS / f"{name}.glb"
        tris, mats = export_glb(obj, glb)
        dims = obj.dimensions
        print(
            f"EXPORTED {glb.name}: {dims.x*100:.1f}x{dims.y*100:.1f}x{dims.z*100:.1f} cm ({tris} tris, {mats} mats)",
            flush=True,
        )
        if not args.skip_render:
            for p in render_studio_pair(obj, REVIEW / name, samples=args.samples):
                tag = "Side" if "side" in p.name else "3/4"
                tiles.append((f"{name} ({tag}) — {tris} tris", p))

    if tiles:
        sheet = REVIEW / "sniper_ghillie_bipod_sheet.jpg"
        build_contact_sheet(tiles, sheet)
        print(f"RENDERED_SHEET {sheet}", flush=True)


if __name__ == "__main__":
    main()
