"""Generate 3D sniper team equipment assets (M40A5 rifle, Leupold Mk 4 spotting scope, military binoculars).

Run with the project's Blender Python interpreter:
  Intermediate\\ApacheArtPython\\Scripts\\python.exe Tools\\create_riverfront_sniper_equipment.py

Canonical weapon/optic coordinates (matching SM_OPFOR_SVD / SM_M4A1):
  - Metres, Z-up, +X forward (muzzle / objective lens), -X rear (buttstock / eyepiece).
  - Exports single-mesh GLBs to SourceAssets/Riverfront/SniperEquipment/
    and one tiled Cycles studio review sheet to ReferenceArchive/Riverfront/SniperEquipment/studio-reviews/.
"""

from __future__ import annotations

import argparse
import math
import sys
from pathlib import Path

import bpy
import bmesh
from mathutils import Euler, Matrix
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
    roughness: float = 0.5,
    coat: float = 0.0,
) -> bpy.types.Material:
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (*color, 1.0)
        bsdf.inputs["Metallic"].default_value = metallic
        bsdf.inputs["Roughness"].default_value = roughness
        if "Coat Weight" in bsdf.inputs:
            bsdf.inputs["Coat Weight"].default_value = coat
    return mat


def _finish_part(bm: bmesh.types.BMesh, name: str, mat: bpy.types.Material, smooth: bool = True) -> bpy.types.Object:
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
    bevel: float = 0.0025,
) -> bpy.types.Object:
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    scale_m = Matrix.Diagonal((size[0], size[1], size[2], 1.0))
    bmesh.ops.transform(bm, matrix=scale_m, verts=bm.verts)
    if bevel > 0.0:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=min(bevel, min(size) * 0.25), segments=2, affect="EDGES", clamp_overlap=True)
    xf = Matrix.Translation(center) @ Euler([math.radians(a) for a in rot_deg], "XYZ").to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=xf, verts=bm.verts)
    return _finish_part(bm, name, mat, smooth=False)


def add_cylinder_x(
    name: str,
    x0: float,
    x1: float,
    r0: float,
    r1: float,
    mat: bpy.types.Material,
    y: float = 0.0,
    z: float = 0.0,
    segs: int = 20,
) -> bpy.types.Object:
    """Create a tapered cylinder aligned along +X from x0 to x1."""
    bm = bmesh.new()
    length = abs(x1 - x0)
    bmesh.ops.create_cone(
        bm,
        cap_ends=True,
        cap_tris=False,
        segments=segs,
        radius1=r0,
        radius2=r1,
        depth=length,
    )
    # Default cone is Z-aligned (-depth/2..+depth/2); rotate +90 around Y so +Z becomes +X
    rot = Euler((0.0, math.radians(90.0), 0.0), "XYZ").to_matrix().to_4x4()
    xf = Matrix.Translation(((x0 + x1) * 0.5, y, z)) @ rot
    bmesh.ops.transform(bm, matrix=xf, verts=bm.verts)
    return _finish_part(bm, name, mat, smooth=True)


def add_cylinder_z(
    name: str,
    center: tuple[float, float, float],
    radius: float,
    length: float,
    mat: bpy.types.Material,
    rot_deg: tuple[float, float, float] = (0.0, 0.0, 0.0),
    segs: int = 16,
) -> bpy.types.Object:
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=segs, radius1=radius, radius2=radius, depth=length)
    xf = Matrix.Translation(center) @ Euler([math.radians(a) for a in rot_deg], "XYZ").to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=xf, verts=bm.verts)
    return _finish_part(bm, name, mat, smooth=True)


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
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0002)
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


# =============================================================================
# 1. USMC M40A5 Bolt-Action Sniper Rifle (SM_US_M40)
# =============================================================================

def build_us_m40() -> bpy.types.Object:
    m_stock = make_pbr_mat("M_M40_OliveStock", (0.17, 0.21, 0.13), metallic=0.0, roughness=0.68)
    m_steel = make_pbr_mat("M_M40_DarkSteel", (0.09, 0.10, 0.11), metallic=0.82, roughness=0.38)
    m_scope = make_pbr_mat("M_M40_ScopeBody", (0.06, 0.065, 0.07), metallic=0.45, roughness=0.34)
    m_rubber = make_pbr_mat("M_M40_BlackRubber", (0.04, 0.04, 0.045), metallic=0.0, roughness=0.82)
    m_glass = make_pbr_mat("M_M40_OpticGlass", (0.04, 0.24, 0.19), metallic=0.15, roughness=0.05, coat=1.0)

    # McMillan A4 fiberglass tactical stock (-0.42..+0.30 m, continuous zero-gap wrist into chassis)
    add_box("ButtStock", (-0.285, 0.0, -0.022), (0.255, 0.042, 0.092), m_stock, bevel=0.006)
    add_box("StockWrist", (-0.145, 0.0, -0.018), (0.110, 0.042, 0.056), m_stock, bevel=0.005)
    add_box("ButtHook", (-0.245, 0.0, -0.066), (0.145, 0.036, 0.030), m_stock, bevel=0.005)
    add_box("CheekRiser", (-0.265, 0.0, 0.030), (0.145, 0.044, 0.026), m_stock, bevel=0.006)
    add_box("ButtPad", (-0.418, 0.0, -0.024), (0.022, 0.043, 0.116), m_rubber, bevel=0.004)
    add_box("PistolGrip", (-0.122, 0.0, -0.068), (0.054, 0.038, 0.104), m_stock, rot_deg=(0.0, 22.0, 0.0), bevel=0.006)
    add_box("ChassisMid", (-0.015, 0.0, -0.022), (0.210, 0.046, 0.058), m_stock, bevel=0.004)
    add_box("Forend", (0.185, 0.0, -0.024), (0.250, 0.048, 0.046), m_stock, bevel=0.005)

    # Steel receiver, bolt handle, 5-round detachable box mag, trigger guard
    add_cylinder_x("Receiver", -0.105, 0.095, 0.019, 0.019, m_steel, z=0.010, segs=18)
    add_box("ActionRail", (-0.095, 0.0, 0.031), (0.185, 0.022, 0.012), m_steel, bevel=0.0015)
    add_cylinder_z("BoltStem", (-0.078, 0.028, 0.002), 0.005, 0.044, m_steel, rot_deg=(65.0, 12.0, 0.0), segs=12)
    add_cylinder_z("BoltKnob", (-0.074, 0.050, -0.012), 0.011, 0.018, m_steel, rot_deg=(65.0, 12.0, 0.0), segs=14)
    add_box("DetachMag", (0.008, 0.0, -0.070), (0.072, 0.026, 0.068), m_steel, rot_deg=(0.0, 5.0, 0.0), bevel=0.002)
    add_box("TriggerGuard", (-0.074, 0.0, -0.060), (0.056, 0.014, 0.024), m_steel, bevel=0.002)

    # Free-floated heavy barrel + SureFire tactical muzzle brake (+0.095..+0.700 m)
    add_cylinder_x("Barrel", 0.095, 0.648, 0.0155, 0.0115, m_steel, z=0.012, segs=18)
    add_cylinder_x("MuzzleBrake", 0.646, 0.704, 0.0145, 0.0145, m_steel, z=0.012, segs=16)

    # Forend Harris bipod swivel stud (folded & deployed bipods attach dynamically as SM_Sniper_BipodFolded/Deployed)
    add_box("BipodStud", (0.265, 0.0, -0.048), (0.030, 0.026, 0.012), m_steel, bevel=0.002)

    # High-power Leupold Mark 4 tactical telescopic rifle scope (Z = +0.068 m)
    add_box("RingRear", (-0.060, 0.0, 0.050), (0.024, 0.036, 0.034), m_steel, bevel=0.002)
    add_box("RingFront", (0.052, 0.0, 0.050), (0.024, 0.036, 0.034), m_steel, bevel=0.002)
    add_cylinder_x("ScopeOcular", -0.178, -0.100, 0.022, 0.020, m_scope, z=0.068, segs=20)
    add_cylinder_x("ScopeTube", -0.100, 0.095, 0.016, 0.016, m_scope, z=0.068, segs=20)
    add_cylinder_x("ScopeBell", 0.095, 0.145, 0.016, 0.028, m_scope, z=0.068, segs=22)
    add_cylinder_x("ScopeSunshade", 0.145, 0.238, 0.0285, 0.0285, m_scope, z=0.068, segs=22)
    add_cylinder_x("ScopeFrontGlass", 0.228, 0.236, 0.025, 0.025, m_glass, z=0.068, segs=20)
    add_cylinder_x("ScopeRearGlass", -0.179, -0.173, 0.018, 0.018, m_glass, z=0.068, segs=18)
    # Tall tactical elevation & windage turrets
    add_cylinder_z("ElevTurret", (-0.004, 0.0, 0.095), 0.012, 0.024, m_scope, segs=16)
    add_cylinder_z("WindTurret", (-0.004, 0.026, 0.068), 0.011, 0.022, m_scope, rot_deg=(90.0, 0.0, 0.0), segs=16)
    add_cylinder_z("ParallaxTurret", (-0.004, -0.024, 0.068), 0.010, 0.018, m_scope, rot_deg=(90.0, 0.0, 0.0), segs=16)

    return join_all("SM_US_M40", max_tris=6000)


# =============================================================================
# 2. US Leupold Mark 4 Tactical Spotting Scope (SM_US_LeupoldScope)
# =============================================================================

def build_us_leupold_scope() -> bpy.types.Object:
    m_tan = make_pbr_mat("M_Leupold_TanBody", (0.42, 0.36, 0.25), metallic=0.08, roughness=0.58)
    m_rubber = make_pbr_mat("M_Leupold_DarkRubber", (0.05, 0.052, 0.055), metallic=0.0, roughness=0.80)
    m_steel = make_pbr_mat("M_Leupold_DarkSteel", (0.09, 0.095, 0.105), metallic=0.78, roughness=0.40)
    m_glass = make_pbr_mat("M_Leupold_OpticGlass", (0.03, 0.25, 0.22), metallic=0.18, roughness=0.04, coat=1.0)

    # Straight tactical Leupold Mark 4 12-40x60 silhouette (-0.14..+0.22 m)
    add_cylinder_x("Eyecup", -0.145, -0.112, 0.023, 0.025, m_rubber, z=0.012, segs=20)
    add_cylinder_x("Eyepiece", -0.112, -0.055, 0.024, 0.028, m_tan, z=0.012, segs=20)
    add_cylinder_x("ZoomRing", -0.085, -0.052, 0.029, 0.029, m_rubber, z=0.012, segs=20)
    add_cylinder_x("RearLens", -0.146, -0.140, 0.017, 0.017, m_glass, z=0.012, segs=18)

    # Distinctive inverted-prism stepped middle body (overlapped cleanly into eyepiece & focus collar)
    add_box("PrismBody", (-0.004, 0.0, 0.004), (0.126, 0.064, 0.072), m_tan, bevel=0.010)
    add_cylinder_x("FocusCollar", 0.036, 0.088, 0.036, 0.038, m_rubber, z=0.0, segs=22)
    add_cylinder_x("ObjectiveCone", 0.080, 0.174, 0.036, 0.045, m_tan, z=0.0, segs=24)
    add_cylinder_x("ObjectiveHood", 0.168, 0.224, 0.046, 0.047, m_rubber, z=0.0, segs=24)
    add_cylinder_x("ObjectiveLens", 0.214, 0.226, 0.041, 0.041, m_glass, z=0.0, segs=22)

    # Top accessory Picatinny rail + bottom tripod foot & compact grip base
    add_box("TopRail", (0.005, 0.0, 0.046), (0.098, 0.022, 0.010), m_steel, bevel=0.0015)
    add_box("TripodFoot", (0.012, 0.0, -0.042), (0.058, 0.036, 0.020), m_steel, bevel=0.002)

    return join_all("SM_US_LeupoldScope", max_tris=4000)


# =============================================================================
# 3. Taliban Military Twin-Barrel Binoculars (SM_OPFOR_Binoculars)
# =============================================================================

def build_opfor_binoculars() -> bpy.types.Object:
    m_body = make_pbr_mat("M_Bino_Body", (0.12, 0.13, 0.11), metallic=0.22, roughness=0.58)
    m_rubber = make_pbr_mat("M_Bino_Rubber", (0.045, 0.045, 0.048), metallic=0.0, roughness=0.84)
    m_steel = make_pbr_mat("M_Bino_Steel", (0.18, 0.19, 0.20), metallic=0.75, roughness=0.38)
    m_glass = make_pbr_mat("M_Bino_Glass", (0.05, 0.20, 0.28), metallic=0.20, roughness=0.05, coat=1.0)

    for sign, tag in ((-1.0, "L"), (1.0, "R")):
        y_eye = sign * 0.034
        y_obj = sign * 0.048
        add_cylinder_x(f"Eyecup_{tag}", -0.075, -0.044, 0.018, 0.019, m_rubber, y=y_eye, segs=18)
        add_cylinder_x(f"EyeGlass_{tag}", -0.077, -0.071, 0.013, 0.013, m_glass, y=y_eye, segs=16)
        add_box(f"Prism_{tag}", (-0.014, sign * 0.042, 0.0), (0.078, 0.046, 0.044), m_body, bevel=0.008)
        add_cylinder_x(f"Barrel_{tag}", 0.008, 0.098, 0.024, 0.030, m_body, y=y_obj, segs=20)
        add_cylinder_x(f"Rim_{tag}", 0.092, 0.112, 0.031, 0.031, m_rubber, y=y_obj, segs=20)
        add_cylinder_x(f"ObjGlass_{tag}", 0.106, 0.114, 0.026, 0.026, m_glass, y=y_obj, segs=18)

    # Central hinge axis + twin bridges + knurled focus wheel
    add_cylinder_x("HingeAxis", -0.050, 0.068, 0.008, 0.008, m_steel, segs=14)
    add_box("RearBridge", (-0.042, 0.0, 0.0), (0.016, 0.072, 0.016), m_steel, bevel=0.002)
    add_box("FrontBridge", (0.042, 0.0, 0.0), (0.022, 0.096, 0.016), m_steel, bevel=0.002)
    add_cylinder_x("FocusWheel", -0.022, 0.008, 0.015, 0.015, m_rubber, segs=16)

    return join_all("SM_OPFOR_Binoculars", max_tris=3500)


# =============================================================================
# Fast Cycles Studio Contact Sheet Renderer
# =============================================================================

def setup_studio(samples: int = 16) -> tuple[bpy.types.Scene, bpy.types.Object]:
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = samples
    scene.cycles.use_denoising = False
    scene.render.resolution_x = 640
    scene.render.resolution_y = 360
    scene.render.image_settings.file_format = "PNG"

    world = bpy.data.worlds.new("StudioWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.14, 0.16, 0.19, 1.0)
        bg.inputs[1].default_value = 1.1

    for name, loc, energy in (
        ("Key", (1.2, -1.6, 1.4), 140.0),
        ("Fill", (-1.4, -1.1, 0.8), 65.0),
        ("Rim", (-0.6, 1.6, 1.1), 90.0),
    ):
        ld = bpy.data.lights.new(name, type="AREA")
        ld.energy = energy
        ld.size = 1.2
        lo = bpy.data.objects.new(name, ld)
        lo.location = loc
        direction = (-lo.location).normalized()
        lo.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
        bpy.context.collection.objects.link(lo)

    cd = bpy.data.cameras.new("Cam")
    cd.lens = 55.0
    cam = bpy.data.objects.new("Cam", cd)
    bpy.context.collection.objects.link(cam)
    scene.camera = cam
    return scene, cam


def render_pair(obj: bpy.types.Object, cam_dist: float, samples: int, temp_dir: Path) -> list[Image.Image]:
    scene, cam = setup_studio(samples=samples)
    cx = (obj.bound_box[0][0] + obj.bound_box[4][0]) * 0.5
    cz = (obj.bound_box[0][2] + obj.bound_box[1][2]) * 0.5
    target = (cx, 0.0, cz)
    views = (
        ("side", (cx, -cam_dist * 1.15, cz + cam_dist * 0.05)),
        ("three_quarter", (cx + cam_dist * 0.72, -cam_dist * 0.78, cz + cam_dist * 0.34)),
    )
    out: list[Image.Image] = []
    for tag, loc in views:
        cam.location = loc
        direction = (
            Matrix.Translation(target).to_translation() - cam.location
        ).normalized()
        cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
        p = temp_dir / f"_{obj.name}_{tag}.png"
        scene.render.filepath = str(p)
        bpy.ops.render.render(write_still=True)
        out.append(Image.open(p).convert("RGB"))
        p.unlink(missing_ok=True)
    return out


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--samples", type=int, default=16)
    parser.add_argument("--skip-render", action="store_true")
    args = parser.parse_args()

    ASSETS.mkdir(parents=True, exist_ok=True)
    REVIEW.mkdir(parents=True, exist_ok=True)
    bpy.context.preferences.filepaths.save_version = 0

    specs = (
        ("SM_US_M40", build_us_m40, 1.56, "US M40A5 Sniper Rifle"),
        ("SM_US_LeupoldScope", build_us_leupold_scope, 0.60, "US Leupold Mk 4 Spotting Scope"),
        ("SM_OPFOR_Binoculars", build_opfor_binoculars, 0.40, "Taliban Military Binoculars"),
    )

    rows: list[tuple[str, list[Image.Image]]] = []
    for name, builder, dist, title in specs:
        clear_scene()
        obj = builder()
        tris, mats = export_glb(obj, ASSETS / f"{name}.glb")
        dims = obj.dimensions
        print(
            f"EXPORTED {name}.glb: {dims.x*100:.1f}x{dims.y*100:.1f}x{dims.z*100:.1f} cm "
            f"({tris} tris, {mats} mats)",
            flush=True,
        )
        if not args.skip_render:
            imgs = render_pair(obj, dist, args.samples, REVIEW)
            rows.append((f"{title}  ({dims.x*100:.1f}cm, {tris} tris)", imgs))

    if rows:
        pw, ph = rows[0][1][0].size
        pad = 12
        sheet = Image.new("RGB", (pw * 2 + pad * 3, len(rows) * (ph + pad) + pad), (18, 22, 26))
        draw = ImageDraw.Draw(sheet)
        for r, (label, (img_side, img_34)) in enumerate(rows):
            y = pad + r * (ph + pad)
            sheet.paste(img_side, (pad, y))
            sheet.paste(img_34, (pad * 2 + pw, y))
            draw.rectangle((pad + 6, y + 6, pad + 380, y + 26), fill=(10, 14, 18))
            draw.text((pad + 12, y + 10), f"{label}  [SIDE]", fill=(235, 240, 244))
            draw.rectangle((pad * 2 + pw + 6, y + 6, pad * 2 + pw + 220, y + 26), fill=(10, 14, 18))
            draw.text((pad * 2 + pw + 12, y + 10), "FRONT 3/4 VIEW", fill=(235, 240, 244))
        out_sheet = REVIEW / "sniper_equipment_sheet.jpg"
        sheet.save(out_sheet, quality=92)
        print(f"RENDERED_SHEET {out_sheet}", flush=True)


if __name__ == "__main__":
    main()
