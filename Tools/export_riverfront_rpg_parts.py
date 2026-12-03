"""Export separate empty RPG-7 tube and standalone PG-7V rocket GLBs for Unreal.

Reuses the exact OPFOR RPG-7 geometry from Tools/riverfront_opfor_props.py so
the empty launcher (SM_OPFOR_RPGTube.glb) and detachable/flying PG-7V rocket
(SM_OPFOR_RPGRocket.glb) match the existing OPFOR infantry art seamlessly.

Run with:
  Intermediate/ApacheArtPython/Scripts/python.exe Tools/export_riverfront_rpg_parts.py
"""

from __future__ import annotations

import math
import sys
from pathlib import Path

import bpy

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT / "Tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "Tools"))

import riverfront_art_geometry as art
import riverfront_opfor_props as props

OUT = ROOT / "SourceAssets/Riverfront/TalibanInfantry/Squad"


def export_joined_glb(name: str, builder_fn) -> None:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    art.PARTS.clear()
    palette = props.materials()
    eq = props.Equipment(palette)
    builder_fn(eq)
    props.wood_uv(art.PARTS, palette)

    # Apply modifiers and join into a single clean StaticMesh for Unreal import
    deps = bpy.context.evaluated_depsgraph_get()
    temps = []
    for o in list(art.PARTS):
        if o.type != "MESH" or not o.data or len(o.data.polygons) == 0:
            continue
        eval_o = o.evaluated_get(deps)
        mesh_data = bpy.data.meshes.new_from_object(
            eval_o, preserve_all_data_layers=True, depsgraph=deps
        )
        mesh_data.transform(o.matrix_world)
        tmp = bpy.data.objects.new(f"__tmp_{len(temps)}", mesh_data)
        bpy.context.scene.collection.objects.link(tmp)
        temps.append(tmp)

    bpy.ops.object.select_all(action="DESELECT")
    for t in temps:
        t.select_set(True)
    bpy.context.view_layer.objects.active = temps[0]
    if len(temps) > 1:
        bpy.ops.object.join()
    joined = bpy.context.active_object
    joined.name = name
    joined.data.name = name

    OUT.mkdir(parents=True, exist_ok=True)
    dest = OUT / f"{name}.glb"
    bpy.ops.export_scene.gltf(
        filepath=str(dest),
        use_selection=True,
        export_format="GLB",
        export_apply=True,
        export_animations=False,
        export_materials="EXPORT",
    )
    print(f"Exported {dest} ({len(joined.data.polygons)} polys)", flush=True)


def build_rpg_tube(eq: props.Equipment) -> None:
    """RPG-7 launcher tube WITHOUT the warhead so it appears empty after firing."""
    eq.axial("External launch tube", -0.395, 0.382, 0.025, "steel", 0.023)
    eq.axial("Hollow muzzle bore", 0.376, 0.383, 0.019, "dark")
    eq.axial("Dark rear flare", -0.584, -0.390, 0.051, "steel", 0.026)
    eq.axial("Flare rim", -0.592, -0.576, 0.054, "edge", 0.053)
    eq.axial("Dark back face", -0.593, -0.591, 0.045, "dark")
    eq.axial("Rear wood collar", -0.398, -0.341, 0.030, "shield", 0.034)
    eq.axial("Wood heat shield", -0.344, -0.014, 0.034, "shield", 0.041)
    eq.axial("Tapered wood end", -0.018, 0.008, 0.041, "shield", 0.028)
    for x, radius in ((-0.365, 0.034), (-0.221, 0.038), (-0.017, 0.043), (0.329, 0.028)):
        eq.axial("Exterior ferrule", x - 0.007, x + 0.007, radius, "edge")
    for x, z in ((0.055, -0.023), (0.208, -0.021)):
        eq.box("Grip mount", (x, 0, z), (0.053, 0.040, 0.029), "steel")
        eq.grip(x, z - 0.009, "wood")
    eq.guard(0.239, -0.034)
    eq.front_sight(0.318, 0.057)
    eq.profile("Rear sight silhouette", [(0.060, 0.021), (0.069, 0.070), (0.091, 0.067), (0.103, 0.026)], 0.021, "steel")


def build_rpg_rocket(eq: props.Equipment) -> None:
    """Standalone PG-7V rocket: warhead at X=0..0.323 m + booster/motor stem back to -0.22 m."""
    # Rear booster stem (sits inside the barrel when loaded, visible when reloading or flying!)
    eq.axial("Booster tail stem", -0.220, 0.010, 0.013, "olive", 0.016)
    eq.axial("Rocket nozzle collar", -0.228, -0.205, 0.017, "edge", 0.015)
    # 4 compact tail stabilizer fins
    for i in range(4):
        ang = i * (math.pi / 2.0) + math.pi / 4.0
        dy = math.cos(ang) * 0.042
        dz = math.sin(ang) * 0.042
        eq.line(
            f"Stabilizer fin {i+1}",
            [(-0.215, dy * 0.3, dz * 0.3), (-0.200, dy, dz), (-0.145, dy * 0.85, dz * 0.85)],
            0.0035,
            "steel",
        )
    # Iconic bulbous PG-7V warhead & stand-off nose cone (matches Equipment.rocket exactly)
    eq.rocket((0.0, 0.0, 0.0), (1.0, 0.0, 0.0), size=1.0)


def main() -> None:
    export_joined_glb("SM_OPFOR_RPGTube", build_rpg_tube)
    export_joined_glb("SM_OPFOR_RPGRocket", build_rpg_rocket)


if __name__ == "__main__":
    main()
