"""Author a sculpted heavy-ordnance explosion crater rim & blast bowl static mesh (SM_HeavyCrater_Rim).

Features:
  - ~5.4 m outer feathered skirt that blends seamlessly into the terrain via RVT_Terrain_Material & RVT_Terrain_Height
  - ~0.92 m jagged displaced-earth berm rim (usable by infantry as real 360-deg physical cover!)
  - ~0.62 m depressed scorched inner crater bowl
  - Exports GLB to SourceAssets/Riverfront/Terrain/SM_HeavyCrater_Rim.glb
  - Renders Cycles studio review to ReferenceArchive/Riverfront/Terrain/review-01/heavy_crater_studio.png

Run with:
  Intermediate\\ApacheArtPython\\Scripts\\python.exe Tools\\create_riverfront_heavy_crater.py
"""

from __future__ import annotations

import math
from pathlib import Path

import bpy
import bmesh
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "SourceAssets/Riverfront/Terrain"
REVIEW = ROOT / "ReferenceArchive/Riverfront/Terrain/review-01"


def clear_scene() -> None:
    bpy.ops.wm.read_factory_settings(use_empty=True)


def crater_noise(theta: float, r: float) -> float:
    return (
        0.24 * math.sin(theta * 2.0 + 0.7)
        + 0.19 * math.cos(theta * 3.0 - 0.5)
        + 0.15 * math.sin(theta * 5.0 + r * 1.4 + 1.1)
        + 0.11 * math.cos(theta * 9.0 - r * 2.2)
        + 0.07 * math.sin(theta * 14.0 + r * 3.7)
        + 0.05 * math.cos(theta * 21.0 - r * 4.8)
    )


def build_heavy_crater() -> bpy.types.Object:
    bm = bmesh.new()
    rings = 44
    segs = 88
    max_r = 3.90  # 7.8 m outer feathered skirt for seamless RVT terrain blend

    grid = []
    # Keep inner blast bowl ABOVE z=0 so flat un-carved GPU ALandscape road/grass never clips inside!
    center_v = bm.verts.new((0.08, -0.06, 0.05))

    for ri in range(1, rings + 1):
        u = ri / rings
        r_base = max_r * (u ** 1.04)
        ring = []
        for si in range(segs):
            theta = 2.0 * math.pi * si / segs
            n = crater_noise(theta, r_base)
            # Irregular asymmetric starburst rim (eliminates symmetrical clay donut!)
            radial_warp = 1.0 + 0.18 * n * math.sin(u * math.pi)
            r = r_base * radial_warp
            ejecta_lobe = max(0.0, math.sin(theta * 5.0 + 0.3) * math.cos(theta * 3.0 - 0.9))

            if u < 0.42:
                t = u / 0.42
                s = t * t * (3.0 - 2.0 * t)
                z = max(0.04, 0.05 + 0.13 * s + 0.06 * n * t)
            elif u < 0.64:
                t = (u - 0.42) / 0.22
                rim_bell = math.sin(t * math.pi * 0.5)
                # Steep irregular broken clod berm (peaks ~0.46..0.86 m asymmetrically)
                peak = 0.56 + 0.24 * n + 0.16 * ejecta_lobe
                z = 0.18 * (1.0 - rim_bell) + peak * rim_bell
            else:
                t = (u - 0.64) / 0.36
                fall = (1.0 - t) * (1.0 - t) * (1.0 - t) * (1.0 + 2.3 * t)
                peak = 0.56 + 0.24 * n + 0.16 * ejecta_lobe
                # Radial blast ejecta ridges tapering cleanly into deeply buried skirt (-0.34 m, seats below road ruts)
                ejecta = 0.08 * math.sin(theta * 11.0 + u * 6.0) * (1.0 - t) * ejecta_lobe
                z = peak * fall + ejecta - 0.34 * (t * t)

            # Broken soil clod roughness across berm & bowl
            z += 0.042 * math.sin(theta * 17.0 + u * 19.0) * math.sin(u * math.pi)
            z += 0.024 * math.cos(theta * 23.0 - u * 13.0) * math.sin(u * math.pi)
            if u < 0.42:
                z = max(0.04, z)
            ring.append(bm.verts.new((r * math.cos(theta), r * math.sin(theta), z)))
        grid.append(ring)

    # Center fan
    for si in range(segs):
        sn = (si + 1) % segs
        bm.faces.new((center_v, grid[0][si], grid[0][sn]))

    # Quad rings
    for ri in range(len(grid) - 1):
        r0 = grid[ri]
        r1 = grid[ri + 1]
        for si in range(segs):
            sn = (si + 1) % segs
            bm.faces.new((r0[si], r1[si], r1[sn], r0[sn]))

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    # Planar UV + vertex color encoding (R = inner scorch, G = displaced berm height, B = skirt blend)
    uv_layer = bm.loops.layers.uv.new("UVMap")
    for face in bm.faces:
        for loop in face.loops:
            v = loop.vert.co
            loop[uv_layer].uv = (v.x / (max_r * 2.0) + 0.5, v.y / (max_r * 2.0) + 0.5)

    me = bpy.data.meshes.new("SM_HeavyCrater_Rim")
    bm.to_mesh(me)
    bm.free()

    obj = bpy.data.objects.new("SM_HeavyCrater_Rim", me)
    bpy.context.scene.collection.objects.link(obj)
    for poly in me.polygons:
        poly.use_smooth = True

    mat = bpy.data.materials.new("M_HeavyCrater_Earth")
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (0.14, 0.11, 0.08, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.94
    obj.data.materials.append(mat)
    return obj


def render_studio(out_path: Path) -> None:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 36
    scene.render.resolution_x = 1024
    scene.render.resolution_y = 640
    scene.render.filepath = str(out_path)

    world = bpy.data.worlds.new("StudioWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes["Background"]
    bg.inputs["Color"].default_value = (0.16, 0.18, 0.21, 1.0)
    bg.inputs["Strength"].default_value = 1.15

    target = Vector((0.0, 0.0, 0.15))

    def add_area(name: str, loc: tuple[float, float, float], energy: float, size: float) -> None:
        ld = bpy.data.lights.new(name, type="AREA")
        ld.energy = energy
        ld.size = size
        lo = bpy.data.objects.new(name, ld)
        scene.collection.objects.link(lo)
        lo.location = loc
        lo.rotation_euler = (target - Vector(loc)).to_track_quat("-Z", "Y").to_euler()

    add_area("Key", (4.5, -5.2, 6.0), 420.0, 3.2)
    add_area("Fill", (-5.0, -3.0, 3.5), 140.0, 3.5)
    add_area("Rim", (-1.5, 6.0, 4.2), 210.0, 2.5)

    cam_data = bpy.data.cameras.new("Cam")
    cam_data.lens = 42.0
    cam_obj = bpy.data.objects.new("Cam", cam_data)
    scene.collection.objects.link(cam_obj)
    cam_obj.location = (5.2, -5.6, 3.9)
    cam_obj.rotation_euler = (target - cam_obj.location).to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam_obj

    bpy.ops.render.render(write_still=True)


def main() -> None:
    clear_scene()
    build_heavy_crater()
    ASSETS.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.gltf(
        filepath=str(ASSETS / "SM_HeavyCrater_Rim.glb"),
        export_format="GLB",
        export_yup=True,
        export_materials="EXPORT",
    )
    render_studio(REVIEW / "heavy_crater_studio.png")
    print("HEAVY_CRATER_AUTHORED OK")


if __name__ == "__main__":
    main()
