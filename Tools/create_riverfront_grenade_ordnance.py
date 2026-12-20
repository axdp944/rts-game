"""Author high-detail 40 mm M406 (M203) & M430 (Mk 19) grenade projectile 3D assets.

Run with the project's Blender Python interpreter:
  Intermediate\\ApacheArtPython\\Scripts\\python.exe Tools\\create_riverfront_grenade_ordnance.py

Canonical coordinates (matching SM_US_AT4_Rocket / SM_AGM114_Hellfire / SM_Hydra70_Rocket):
  - Metres, Z-up, +X forward (nose fuze), -X rear (base).
  - Exports GLBs to SourceAssets/Riverfront/GrenadeOrdnance/
  - Renders Cycles studio review images to ReferenceArchive/Riverfront/GrenadeOrdnance/review-01/
"""

from __future__ import annotations

import math
from pathlib import Path

import bpy
import bmesh
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "SourceAssets/Riverfront/GrenadeOrdnance"
REVIEW = ROOT / "ReferenceArchive/Riverfront/GrenadeOrdnance/review-01"


def clear_scene() -> None:
    bpy.ops.wm.read_factory_settings(use_empty=True)


def make_mat(
    name: str,
    color: tuple[float, float, float],
    metallic: float = 0.0,
    roughness: float = 0.5,
    coat: float = 0.0,
) -> bpy.types.Material:
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (*color, 1.0)
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness
    if "Coat Weight" in bsdf.inputs and coat > 0.0:
        bsdf.inputs["Coat Weight"].default_value = coat
    return mat


def link_obj(mesh: bpy.types.Mesh, name: str, mat: bpy.types.Material) -> bpy.types.Object:
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.data.materials.append(mat)
    for poly in mesh.polygons:
        poly.use_smooth = True
    return obj


def add_lathe_x(
    name: str,
    profile: list[tuple[float, float]],
    mat: bpy.types.Material,
    segs: int = 40,
    cap_start: bool = True,
    cap_end: bool = True,
) -> bpy.types.Object:
    bm = bmesh.new()
    rings = []
    for x, r in profile:
        ring = []
        for s in range(segs):
            ang = 2.0 * math.pi * s / segs
            ring.append(bm.verts.new((x, r * math.cos(ang), r * math.sin(ang))))
        rings.append(ring)

    for i in range(len(rings) - 1):
        r0 = rings[i]
        r1 = rings[i + 1]
        for s in range(segs):
            sn = (s + 1) % segs
            bm.faces.new((r0[s], r1[s], r1[sn], r0[sn]))

    if cap_start and profile[0][1] > 1e-5:
        bm.faces.new(list(reversed(rings[0])))
    if cap_end and profile[-1][1] > 1e-5:
        bm.faces.new(rings[-1])

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    return link_obj(me, name, mat)


def add_rifled_driving_band(
    name: str,
    x0: float,
    x1: float,
    r_inner: float,
    r_outer: float,
    grooves: int,
    mat: bpy.types.Material,
) -> bpy.types.Object:
    """Create a finely grooved copper/gilding-metal rotating driving band."""
    bm = bmesh.new()
    segs = grooves * 2
    r0_ring = []
    r1_ring = []
    for s in range(segs):
        ang = 2.0 * math.pi * s / segs
        r = r_outer if (s % 2 == 0) else r_inner
        r0_ring.append(bm.verts.new((x0, r * math.cos(ang), r * math.sin(ang))))
        r1_ring.append(bm.verts.new((x1, r * math.cos(ang), r * math.sin(ang))))

    for s in range(segs):
        sn = (s + 1) % segs
        bm.faces.new((r0_ring[s], r1_ring[s], r1_ring[sn], r0_ring[sn]))

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    return link_obj(me, name, mat)


def build_m406_40mm(x_offset: float = 0.0, y_offset: float = 0.0) -> list[bpy.types.Object]:
    """US M406 / M433 40x46 mm M203 low-velocity projectile (diameter 40 mm, length 76 mm)."""
    m_od = make_mat("M_M406_OliveSkirt", (0.13, 0.16, 0.09), metallic=0.35, roughness=0.46)
    m_gold = make_mat("M_M406_GoldOgive", (0.76, 0.56, 0.14), metallic=0.82, roughness=0.28, coat=0.25)
    m_yellow = make_mat("M_M406_YellowHEBand", (0.85, 0.68, 0.08), metallic=0.05, roughness=0.38)
    m_copper = make_mat("M_M406_CopperBand", (0.68, 0.34, 0.16), metallic=0.88, roughness=0.30)
    m_fuze = make_mat("M_M406_DarkSteel", (0.09, 0.10, 0.11), metallic=0.78, roughness=0.36)

    objs: list[bpy.types.Object] = []

    # Recessed machined steel base plug (-0.036 .. -0.028)
    objs.append(add_lathe_x(
        "M406_BasePlug",
        [(-0.036, 0.0155), (-0.034, 0.0185), (-0.028, 0.0196)],
        m_fuze,
    ))

    # Main olive-drab cylindrical aluminum/steel projectile skirt (-0.028 .. +0.004)
    objs.append(add_lathe_x(
        "M406_BodySkirt",
        [
            (-0.028, 0.0196),
            (-0.024, 0.0200),
            (-0.016, 0.0200),
            (-0.014, 0.0197),
            (-0.004, 0.0197),
            (0.004, 0.0199),
        ],
        m_od,
    ))

    # Rifled copper/gilding-metal rotating driving band near aft skirt
    objs.append(add_rifled_driving_band(
        "M406_DrivingBand", -0.0235, -0.0165, 0.0199, 0.0207, grooves=24, mat=m_copper
    ))

    # High-explosive yellow identification band around mid-body
    objs.append(add_lathe_x(
        "M406_YellowBand",
        [(-0.0045, 0.0201), (0.0015, 0.0201)],
        m_yellow,
        cap_start=False,
        cap_end=False,
    ))

    # Iconic M406/M433 rounded gold anodized ballistic nose dome (+0.004 .. +0.0365)
    ogive_pts = []
    steps = 12
    x_start, x_end = 0.004, 0.0365
    for i in range(steps + 1):
        t = i / steps
        x = x_start + (x_end - x_start) * t
        # Smooth tangent ogive rounding smoothly into fuze tip
        r = 0.0199 * math.pow(max(0.0, 1.0 - t * t * 0.90), 0.56)
        ogive_pts.append((x, max(r, 0.0052)))
    objs.append(add_lathe_x("M406_GoldOgive", ogive_pts, m_gold, cap_start=False, cap_end=False))

    # Point-detonating nose fuze tip (+0.0360 .. +0.0405)
    objs.append(add_lathe_x(
        "M406_FuzeTip",
        [(0.0360, 0.0056), (0.0385, 0.0042), (0.0402, 0.0022), (0.0406, 0.0004)],
        m_fuze,
        cap_start=False,
        cap_end=True,
    ))

    if x_offset != 0.0 or y_offset != 0.0:
        for obj in objs:
            obj.location.x += x_offset
            obj.location.y += y_offset
    return objs


def build_m430_40mm(x_offset: float = 0.0, y_offset: float = 0.0) -> list[bpy.types.Object]:
    """US M430 / M430A1 40x53 mm Mk 19 high-velocity HEDP projectile (diameter 40 mm, length 86 mm)."""
    m_od = make_mat("M_M430_OliveSteel", (0.10, 0.13, 0.08), metallic=0.45, roughness=0.42)
    m_nose = make_mat("M_M430_OliveOgive", (0.14, 0.17, 0.10), metallic=0.52, roughness=0.38)
    m_gold = make_mat("M_M430_GoldFuzeCap", (0.78, 0.58, 0.14), metallic=0.86, roughness=0.25, coat=0.25)
    m_yellow = make_mat("M_M430_YellowHEDPBand", (0.90, 0.72, 0.08), metallic=0.06, roughness=0.34)
    m_copper = make_mat("M_M430_CopperBand", (0.72, 0.36, 0.15), metallic=0.90, roughness=0.28)
    m_steel = make_mat("M_M430_DarkSteel", (0.08, 0.09, 0.10), metallic=0.82, roughness=0.32)

    objs: list[bpy.types.Object] = []

    # High-velocity tapered boat-tail base (-0.040 .. -0.029)
    objs.append(add_lathe_x(
        "M430_BoatTailBase",
        [(-0.040, 0.0145), (-0.036, 0.0175), (-0.029, 0.0198)],
        m_steel,
    ))

    # Main elongated dark-olive steel cylindrical body (-0.029 .. +0.008)
    objs.append(add_lathe_x(
        "M430_Body",
        [
            (-0.029, 0.0198),
            (-0.010, 0.0200),
            (0.008, 0.0199),
        ],
        m_od,
    ))

    # Twin high-velocity copper driving bands (distinctive Mk 19 40x53 mm silhouette)
    objs.append(add_rifled_driving_band(
        "M430_DrivingBandAft", -0.0265, -0.0205, 0.0199, 0.0208, grooves=28, mat=m_copper
    ))
    objs.append(add_rifled_driving_band(
        "M430_DrivingBandFwd", -0.0185, -0.0145, 0.0199, 0.0206, grooves=28, mat=m_copper
    ))

    # Bright yellow HEDP warhead collar band
    objs.append(add_lathe_x(
        "M430_YellowCollar",
        [(0.0010, 0.0202), (0.0085, 0.0202)],
        m_yellow,
        cap_start=False,
        cap_end=False,
    ))

    # Sharper, sleeker high-velocity ballistic ogive (+0.008 .. +0.036)
    ogive_pts = []
    steps = 12
    x_start, x_end = 0.008, 0.036
    for i in range(steps + 1):
        t = i / steps
        x = x_start + (x_end - x_start) * t
        r = 0.0199 * math.pow(max(0.0, 1.0 - t * 0.80), 0.72)
        ogive_pts.append((x, max(r, 0.0072)))
    objs.append(add_lathe_x("M430_BallisticOgive", ogive_pts, m_nose, cap_start=False, cap_end=False))

    # Gold-anodized M549A1 PIBD fuze nose cap (+0.0355 .. +0.0455)
    objs.append(add_lathe_x(
        "M430_GoldFuzeCap",
        [(0.0355, 0.0075), (0.0410, 0.0054), (0.0445, 0.0030), (0.0456, 0.0005)],
        m_gold,
        cap_start=False,
        cap_end=True,
    ))

    if x_offset != 0.0 or y_offset != 0.0:
        for obj in objs:
            obj.location.x += x_offset
            obj.location.y += y_offset
    return objs


def export_glb(path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.gltf(
        filepath=str(path),
        export_format="GLB",
        export_yup=True,
        export_materials="EXPORT",
    )


def render_studio(out_path: Path, cam_pos: tuple[float, float, float], target: tuple[float, float, float]) -> None:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 40
    scene.render.resolution_x = 1024
    scene.render.resolution_y = 640
    scene.render.filepath = str(out_path)

    world = bpy.data.worlds.new("StudioWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes["Background"]
    bg.inputs["Color"].default_value = (0.14, 0.16, 0.19, 1.0)
    bg.inputs["Strength"].default_value = 1.1

    def add_area(name: str, loc: tuple[float, float, float], energy: float, size: float) -> None:
        ld = bpy.data.lights.new(name, type="AREA")
        ld.energy = energy
        ld.size = size
        lo = bpy.data.objects.new(name, ld)
        scene.collection.objects.link(lo)
        lo.location = loc
        direction = Vector(target) - Vector(loc)
        lo.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()

    add_area("Key", (0.18, -0.22, 0.24), 4.2, 0.28)
    add_area("Fill", (-0.22, -0.18, 0.12), 1.8, 0.35)
    add_area("Rim", (-0.05, 0.25, 0.16), 3.0, 0.22)

    cam_data = bpy.data.cameras.new("Cam")
    cam_data.lens = 68.0
    cam_obj = bpy.data.objects.new("Cam", cam_data)
    scene.collection.objects.link(cam_obj)
    cam_obj.location = cam_pos
    cam_obj.rotation_euler = (Vector(target) - Vector(cam_pos)).to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam_obj

    bpy.ops.render.render(write_still=True)


def main() -> None:
    # 1. M406 (M203 40x46 mm)
    clear_scene()
    build_m406_40mm()
    export_glb(ASSETS / "SM_M406_40mm_Grenade.glb")
    render_studio(REVIEW / "m406_40mm_studio.png", (0.075, -0.145, 0.058), (0.002, 0.0, 0.0))

    # 2. M430 (Mk 19 40x53 mm)
    clear_scene()
    build_m430_40mm()
    export_glb(ASSETS / "SM_M430_40mm_Grenade.glb")
    render_studio(REVIEW / "m430_40mm_studio.png", (0.082, -0.155, 0.060), (0.003, 0.0, 0.0))

    # 3. Side-by-side comparison studio sheet
    clear_scene()
    build_m406_40mm(x_offset=0.0, y_offset=-0.032)
    build_m430_40mm(x_offset=0.0, y_offset=0.032)
    render_studio(REVIEW / "grenade_comparison_studio.png", (0.065, -0.215, 0.095), (0.002, 0.0, 0.0))
    print("GRENADE_ORDNANCE_AUTHORED OK")


if __name__ == "__main__":
    main()
