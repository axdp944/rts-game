"""Build a standalone, reference-guided US Army UH-60M/L Black Hawk art study.

Standard US Army troop-transport configuration in CARC olive drab with open
sliding troop doors, visible troop cabin seating, twin cockpit pilots, and
dual M134 7.62 mm Miniguns manned by door gunners in the forward gunner windows.

Run with Intermediate/ApacheArtPython/Scripts/python.exe (requires bpy).
Coordinates: metres, +X nose, +Y port (left), +Z up.
Exports a GLB with named rotor and weapon pivots and an editable Blender scene.
Studio objects are excluded from the GLB. Use --turntable for review frames.
"""

import argparse
import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Euler, Matrix, Vector

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT / "Tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "Tools"))

ASSETS = ROOT / "SourceAssets/Riverfront/BlackHawk"
REVIEW = ROOT / "ReferenceArchive/Riverfront/BlackHawk/studio-reviews"
PARTS = []


def material(name, color, metal=0.0, rough=0.5, weather=False):
    m = bpy.data.materials.new(name)
    m.diffuse_color = (*color, 1)
    m.use_nodes = True
    nodes = m.node_tree.nodes
    bsdf = nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (*color, 1)
    bsdf.inputs["Metallic"].default_value = metal
    bsdf.inputs["Roughness"].default_value = rough
    if weather:
        tex = nodes.new("ShaderNodeTexNoise")
        tex.inputs["Scale"].default_value = 38
        tex.inputs["Detail"].default_value = 2
        ramp = nodes.new("ShaderNodeValToRGB")
        ramp.color_ramp.elements[0].position = 0.16
        ramp.color_ramp.elements[0].color = (*[v * 0.72 for v in color], 1)
        ramp.color_ramp.elements[1].position = 0.84
        ramp.color_ramp.elements[1].color = (*[v * 1.18 for v in color], 1)
        m.node_tree.links.new(tex.outputs["Fac"], ramp.inputs[0])
        m.node_tree.links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])
        bump = nodes.new("ShaderNodeBump")
        bump.inputs["Strength"].default_value = 0.055
        bump.inputs["Distance"].default_value = 0.005
        m.node_tree.links.new(tex.outputs["Fac"], bump.inputs["Height"])
        m.node_tree.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return m


def finish(obj, mat, bevel=0, smooth=False, part=True):
    obj.data.materials.append(mat)
    if bevel:
        mod = obj.modifiers.new("Edge bevel", "BEVEL")
        mod.width, mod.segments = bevel, 2
        obj.modifiers.new("Weighted normals", "WEIGHTED_NORMAL")
    if smooth:
        for p in obj.data.polygons:
            p.use_smooth = True
    if part:
        PARTS.append(obj)
    return obj


def mesh(name, vertices, faces, mat, bevel=0, smooth=False):
    data = bpy.data.meshes.new(name)
    data.from_pydata(vertices, [], faces)
    data.update()
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    obj.select_set(False)
    return finish(obj, mat, bevel=bevel, smooth=smooth)


def box(name, loc, scale, mat, bevel=0.02):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    obj = bpy.context.object
    obj.name, obj.dimensions = name, scale
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    obj.select_set(False)
    return finish(obj, mat, bevel=bevel)


def uv(name, loc, scale, mat):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=24, ring_count=12, radius=1, location=loc)
    obj = bpy.context.object
    obj.name, obj.scale = name, scale
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    obj.select_set(False)
    return finish(obj, mat, smooth=True)


def cylinder(name, a, b, radius, mat, r2=None, sides=20):
    delta = Vector(b) - Vector(a)
    if delta.length < 1e-5:
        return None
    if r2 is None or abs(r2 - radius) < 1e-5:
        bpy.ops.mesh.primitive_cylinder_add(
            vertices=sides, radius=radius, depth=delta.length, location=(Vector(a) + Vector(b)) / 2
        )
    else:
        bpy.ops.mesh.primitive_cone_add(
            vertices=sides, radius1=radius, radius2=r2, depth=delta.length, location=(Vector(a) + Vector(b)) / 2
        )
    obj = bpy.context.object
    obj.name = name
    obj.rotation_euler = delta.to_track_quat("Z", "Y").to_euler()
    obj.select_set(False)
    return finish(obj, mat, smooth=True)


def line(name, points, radius, mat, bevel_res=3):
    curve = bpy.data.curves.new(name, "CURVE")
    curve.dimensions = "3D"
    curve.bevel_depth = radius
    curve.bevel_resolution = bevel_res
    curve.use_fill_caps = True
    spline = curve.splines.new("POLY")
    spline.points.add(len(points) - 1)
    for i, p in enumerate(points):
        spline.points[i].co = (*p, 1)
    obj = bpy.data.objects.new(name, curve)
    bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.convert(target="MESH")
    obj = bpy.context.active_object
    obj.select_set(False)
    return finish(obj, mat, smooth=True)


def plate(name, pts, thickness, mat, bevel=0.008):
    data = bpy.data.meshes.new(name)
    data.from_pydata(pts, [], [list(range(len(pts)))])
    data.update()
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    mod = obj.modifiers.new("Thickness", "SOLIDIFY")
    mod.thickness = thickness
    mod.offset = 0.0
    return finish(obj, mat, bevel=bevel)


def loft(name, rings, mat, cap_start=True, cap_end=True, smooth=True):
    """Loft a sequence of equal-length 3D rings into a clean closed or open shell."""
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
    return mesh(name, verts, faces, mat, smooth=smooth)


def cross_ring(x, y_half, z_bot, z_top, ch_bot=0.18, ch_top=0.22):
    """8-point octagonal cross-section ring at station x."""
    return [
        (x, -y_half * (1 - ch_bot), z_bot),
        (x, y_half * (1 - ch_bot), z_bot),
        (x, y_half, z_bot + (z_top - z_bot) * ch_bot),
        (x, y_half, z_top - (z_top - z_bot) * ch_top),
        (x, y_half * (1 - ch_top), z_top),
        (x, -y_half * (1 - ch_top), z_top),
        (x, -y_half, z_top - (z_top - z_bot) * ch_top),
        (x, -y_half, z_bot + (z_top - z_bot) * ch_bot),
    ]


def pivot(name, loc, children, rot=(0.0, 0.0, 0.0)):
    empty = bpy.data.objects.new(name, None)
    empty.location = loc
    empty.rotation_euler = Euler(rot, "XYZ")
    bpy.context.collection.objects.link(empty)
    bpy.context.view_layer.update()
    inv = empty.matrix_world.inverted()
    for child in children:
        if child is None:
            continue
        mw = child.matrix_world.copy()
        child.parent = empty
        child.matrix_parent_inverse = inv
        child.matrix_world = mw
    PARTS.append(empty)
    return empty


def build_m134_minigun(side, mount_origin, steel, dark, brass, olive):
    """Build a detailed M134 7.62mm Minigun on a Black Hawk window pintle mount.

    side: +1 for port (+Y), -1 for starboard (-Y).
    mount_origin: (x, y, z) pivot center in the gunner window.
    Returns (gun_pivot, barrel_pivot).
    """
    prefix = "Port" if side > 0 else "Starboard"
    yaw = math.pi / 2 if side > 0 else -math.pi / 2
    pitch = -0.10  # slight downward ready cant for aerial gunnery
    rot_m = Euler((0.0, pitch, yaw), "XYZ").to_matrix()
    orig = Vector(mount_origin)

    def wp(lx, ly, lz):
        v = orig + rot_m @ Vector((lx, ly, lz))
        return (v.x, v.y, v.z)

    # 1) Fixed window mount arm & cylindrical pintle post (attached to airframe)
    arm_base = (mount_origin[0] - 0.02, side * 1.08, 0.92)
    arm_elbow = (mount_origin[0], mount_origin[1], 0.98)
    post_top = (mount_origin[0], mount_origin[1], mount_origin[2] - 0.14)
    cylinder(f"{prefix} M134 window mount arm", arm_base, arm_elbow, 0.034, dark, sides=16)
    cylinder(f"{prefix} M134 pintle post", arm_elbow, post_top, 0.038, dark, sides=18)
    # Cabin ammo can (4,000-rd style rectangular steel/olive magazine box)
    box(f"{prefix} M134 ammo box", (mount_origin[0] - 0.12, side * 0.90, 0.86), (0.36, 0.28, 0.34), olive, 0.015)

    # 2) Swiveling gun assembly (under LeftMinigun_PIVOT / RightMinigun_PIVOT)
    gun_start = len(PARTS)
    # Vertical U-fork cradle around trunnion
    cylinder(f"{prefix} M134 fork stem", wp(0.0, 0.0, -0.15), wp(0.0, 0.0, -0.06), 0.026, steel, sides=14)
    for fy in (-0.095, 0.095):
        cylinder(f"{prefix} M134 fork arm", wp(0.0, fy, -0.07), wp(0.0, fy, 0.03), 0.016, steel, sides=12)
    cylinder(f"{prefix} M134 trunnion bar", wp(0.0, -0.105, 0.01), wp(0.0, 0.105, 0.01), 0.018, steel, sides=14)

    # Rotor housing / receiver body (0.24 m long)
    cylinder(f"{prefix} M134 rotor housing", wp(-0.18, 0.0, 0.02), wp(0.08, 0.0, 0.02), 0.062, dark, sides=20)
    # Feeder / delinker housing on bottom/side
    delink = box(f"{prefix} M134 delinker", wp(-0.08, 0.0, -0.045), (0.15, 0.13, 0.095), steel, 0.010)
    delink.rotation_euler = Euler((0.0, pitch, yaw), "XYZ")
    # Top-mounted 28V DC electric drive motor
    cylinder(f"{prefix} M134 drive motor", wp(-0.16, 0.0, 0.115), wp(0.02, 0.0, 0.115), 0.044, dark, sides=18)
    gearbox = box(f"{prefix} M134 motor gearbox", wp(0.03, 0.0, 0.095), (0.065, 0.085, 0.075), steel, 0.008)
    gearbox.rotation_euler = Euler((0.0, pitch, yaw), "XYZ")

    # Twin rear spade grips + trigger bar (positioned to meet the door gunner's hands)
    spade_frame = box(f"{prefix} M134 spade bracket", wp(-0.24, 0.0, 0.04), (0.11, 0.21, 0.035), steel, 0.005)
    spade_frame.rotation_euler = Euler((0.0, pitch, yaw), "XYZ")
    for gy in (-0.095, 0.095):
        cylinder(f"{prefix} M134 spade grip", wp(-0.28, gy, -0.03), wp(-0.28, gy, 0.10), 0.016, dark, sides=12)
    cylinder(f"{prefix} M134 trigger bar", wp(-0.28, -0.095, 0.085), wp(-0.28, 0.095, 0.085), 0.009, steel, sides=10)

    # Ribbed flexible ammunition feed chute from cabin ammo box to delinker
    chute_pts = [
        (mount_origin[0] - 0.10, side * 0.94, 1.03),
        (mount_origin[0] - 0.05, side * 1.12, 1.12),
        wp(-0.08, 0.0, -0.14),
        wp(-0.08, 0.0, -0.06),
    ]
    line(f"{prefix} M134 ammo feed chute", chute_pts, 0.028, steel, bevel_res=2)
    # Power cable loop from rear motor to mount
    line(
        f"{prefix} M134 power cable",
        [wp(-0.14, 0.04, 0.13), wp(-0.06, 0.09, 0.08), wp(0.02, 0.08, -0.08)],
        0.008,
        dark,
        bevel_res=2,
    )
    # Brass ejection chute stub underneath
    cylinder(f"{prefix} M134 ejection chute", wp(-0.14, 0.0, -0.03), wp(-0.18, 0.0, -0.13), 0.022, brass, sides=10)

    # 3) Rotating 6-barrel cluster (child pivot for future spin animation)
    barrel_start = len(PARTS)
    barrel_len = 0.56  # 22-inch barrels
    cluster_r = 0.036
    for i in range(6):
        ang = i * math.tau / 6.0
        by = cluster_r * math.cos(ang)
        bz = 0.02 + cluster_r * math.sin(ang)
        cylinder(
            f"{prefix} M134 barrel {i+1}",
            wp(0.08, by, bz),
            wp(0.08 + barrel_len, by, bz),
            0.0105,
            dark,
            sides=10,
        )
    # Mid-barrel clamp ring & heavy cylindrical flash suppressor / front clamp
    cylinder(f"{prefix} M134 mid barrel clamp", wp(0.39, 0.0, 0.02), wp(0.43, 0.0, 0.02), 0.052, steel, sides=18)
    cylinder(f"{prefix} M134 muzzle flash suppressor", wp(0.58, 0.0, 0.02), wp(0.67, 0.0, 0.02), 0.055, dark, sides=20)
    # Central rotor shaft inside barrels
    cylinder(f"{prefix} M134 rotor shaft", wp(0.08, 0.0, 0.02), wp(0.60, 0.0, 0.02), 0.015, steel, sides=12)

    barrel_pivot = pivot(
        f"{prefix}Minigun_BARREL_PIVOT",
        wp(0.08, 0.0, 0.02),
        PARTS[barrel_start:],
        rot=(0.0, pitch, yaw),
    )
    gun_parts = [p for p in PARTS[gun_start:] if p.parent is None]
    gun_pivot = pivot(
        f"{prefix}Minigun_PIVOT",
        mount_origin,
        gun_parts,
        rot=(0.0, pitch, yaw),
    )
    return gun_pivot, barrel_pivot


def build():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    PARTS.clear()

    # Materials: authentic dark US Army CARC Olive Drab (FS 34031 Aircraft Green), matte dark trim, clear tinted glass
    carc = material("CARC Olive Drab", (0.056, 0.066, 0.044), metal=0.05, rough=0.72, weather=True)
    carc_dark = material("CARC Dark Trim", (0.032, 0.038, 0.026), metal=0.08, rough=0.66, weather=True)
    interior = material("Cabin Interior Dark", (0.036, 0.040, 0.035), metal=0.05, rough=0.84)
    steel = material("Gunmetal Steel", (0.14, 0.155, 0.16), metal=0.72, rough=0.38)
    dark = material("Matte Black Metal", (0.022, 0.025, 0.028), metal=0.25, rough=0.46)
    silver = material("Hydraulic Chrome", (0.72, 0.75, 0.78), metal=0.92, rough=0.18)
    rubber = material("Tire Rubber", (0.020, 0.022, 0.024), metal=0.0, rough=0.86)
    blade_mat = material("Composite Rotor Blade", (0.032, 0.035, 0.033), metal=0.10, rough=0.48)
    brass = material("Ejection Brass Tint", (0.42, 0.34, 0.15), metal=0.75, rough=0.35)
    seat_olive = material("Troop Seat Olive", (0.085, 0.098, 0.065), metal=0.0, rough=0.86)
    stencil = material("Subdued Army Stencil", (0.015, 0.017, 0.014), metal=0.0, rough=0.80)
    nav_red = material("Nav Light Red", (0.65, 0.05, 0.04), metal=0.1, rough=0.2)
    nav_green = material("Nav Light Green", (0.05, 0.55, 0.08), metal=0.1, rough=0.2)

    # Transparent lightly tinted cockpit & door glazing
    glass = material("Cockpit Tinted Glass", (0.06, 0.11, 0.12), metal=0.04, rough=0.07)
    glass.blend_method = "BLEND"
    bsdf = glass.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Alpha"].default_value = 0.22
    bsdf.inputs["IOR"].default_value = 1.48

    # =========================================================================
    # 1. NOSE & LOWER COCKPIT TUB (X = +6.15 down to +3.00)
    # =========================================================================
    nose_rings = [
        cross_ring(6.15, 0.22, 1.04, 1.32, 0.35, 0.35),
        cross_ring(5.95, 0.52, 0.92, 1.46, 0.30, 0.30),
        cross_ring(5.55, 0.80, 0.78, 1.56, 0.25, 0.25),
        cross_ring(4.85, 0.96, 0.70, 1.62, 0.18, 0.18),
        cross_ring(4.45, 1.04, 0.68, 1.56, 0.14, 0.14),
        cross_ring(3.05, 1.14, 0.68, 1.32, 0.12, 0.10),
    ]
    loft("Nose and lower cockpit hull", nose_rings, carc, cap_start=True, cap_end=True, smooth=True)

    # Nose pitot tubes & lower/upper wire-strike cutters
    for s in (-1, 1):
        cylinder(f"Nose pitot {s}", (5.92, s * 0.38, 1.24), (6.26, s * 0.42, 1.24), 0.011, steel, sides=10)
    plate(
        "Lower wire strike cutter",
        [(4.90, 0.0, 0.70), (5.38, 0.0, 0.75), (5.05, 0.0, 0.42)],
        0.024,
        dark,
        0.004,
    )
    plate(
        "Upper wire strike cutter",
        [(3.48, 0.0, 2.48), (3.85, 0.0, 2.42), (3.30, 0.0, 2.86)],
        0.024,
        dark,
        0.004,
    )

    # Cockpit instrument panel & glare shield inside windshield
    box("Cockpit instrument console", (4.22, 0.0, 1.26), (0.68, 1.62, 0.56), dark, 0.03)
    box("Cockpit center pedestal", (3.85, 0.0, 0.98), (0.95, 0.32, 0.48), interior, 0.02)
    for y_mfd in (-0.52, -0.22, 0.22, 0.52):
        box("Cockpit MFD bezel", (3.88, y_mfd, 1.36), (0.04, 0.22, 0.19), steel, 0.006)

    # Continuous upper cabin & cockpit roof fairing (smooth seam from windshield header to aft transition)
    loft(
        "Cockpit and cabin roof deck",
        [
            cross_ring(3.52, 0.88, 2.38, 2.52, 0.15, 0.25),
            cross_ring(3.02, 1.04, 2.34, 2.54, 0.12, 0.22),
            cross_ring(2.10, 1.13, 2.28, 2.52, 0.10, 0.20),
            cross_ring(0.75, 1.13, 2.26, 2.48, 0.10, 0.20),
            cross_ring(-0.55, 1.12, 2.24, 2.44, 0.12, 0.20),
        ],
        carc,
        cap_start=True,
        cap_end=True,
        smooth=True,
    )
    # Windshield frames (center pillar + port/starboard A-pillars + top/bottom headers)
    cylinder("Windshield center pillar", (4.72, 0.0, 1.60), (3.55, 0.0, 2.45), 0.042, carc_dark, sides=12)
    for s in (-1, 1):
        cylinder(f"Windshield A-pillar {s}", (4.52, s * 0.94, 1.56), (3.48, s * 0.86, 2.42), 0.045, carc_dark, sides=12)
        cylinder(f"Cockpit B-pillar {s}", (3.08, s * 1.12, 1.28), (3.02, s * 1.02, 2.40), 0.055, carc, sides=12)
        cylinder(f"Gunner rear pillar {s}", (2.10, s * 1.16, 0.74), (2.08, s * 1.08, 2.36), 0.062, carc, sides=12)
        # Windshield wipers
        line(f"Windshield wiper {s}", [(4.66, s * 0.18, 1.63), (4.22, s * 0.42, 1.98)], 0.011, dark)

        # Transparent front windshield pane
        plate(
            f"Front windshield glass {s}",
            [
                (4.70, s * 0.03, 1.60),
                (4.52, s * 0.92, 1.56),
                (3.49, s * 0.85, 2.41),
                (3.55, s * 0.03, 2.44),
            ],
            0.014,
            glass,
            0.0,
        )
        # Transparent cockpit side door window
        plate(
            f"Cockpit side glass {s}",
            [
                (4.48, s * 0.96, 1.55),
                (3.12, s * 1.12, 1.32),
                (3.06, s * 1.03, 2.36),
                (3.52, s * 0.88, 2.39),
            ],
            0.014,
            glass,
            0.0,
        )
        # Lower chin observation window
        plate(
            f"Chin observation glass {s}",
            [
                (5.25, s * 0.78, 1.12),
                (4.62, s * 0.96, 1.02),
                (4.56, s * 0.98, 1.46),
                (5.15, s * 0.82, 1.44),
            ],
            0.012,
            glass,
            0.0,
        )
        # Gunner window lower sill (low enough to frame the M134 mount and door gunner cleanly)
        box(f"Gunner lower sill {s}", (2.58, s * 1.12, 0.92), (1.02, 0.14, 0.44), carc, 0.02)

    # =========================================================================
    # 2. OPEN MAIN TROOP CABIN (X = +2.10 to -0.60, sliding doors OPEN!)
    # =========================================================================
    # Cabin floor & lower belly tub (runs under gunner station and main cabin)
    box("Main cabin floor deck", (0.95, 0.0, 0.68), (4.10, 2.28, 0.22), carc, 0.04)
    box("Cabin interior floor mat", (0.78, 0.0, 0.80), (3.40, 2.08, 0.03), interior, 0.005)
    # Rear cabin bulkhead (separating open troop bay from aft fuel/avionics transition)
    box("Rear cabin bulkhead", (-0.58, 0.0, 1.52), (0.18, 2.16, 1.48), interior, 0.02)
    # Forward cabin partial bulkhead behind pilots (with center walkthrough)
    for s in (-1, 1):
        box(f"Cockpit rear bulkhead {s}", (3.02, s * 0.72, 1.54), (0.12, 0.76, 1.46), interior, 0.015)

    # Visible troop transport seats inside the open cabin (two rows of 4 crashworthy seats)
    for row_x, face_dir in ((-0.28, 1), (0.62, -1)):
        for sy in (-0.72, -0.24, 0.24, 0.72):
            box("Troop seat pan", (row_x, sy, 1.12), (0.40, 0.42, 0.06), seat_olive, 0.015)
            box(
                "Troop seat back",
                (row_x - face_dir * 0.18, sy, 1.46),
                (0.06, 0.42, 0.64),
                seat_olive,
                0.015,
            )
            cylinder(
                "Troop seat strut",
                (row_x - face_dir * 0.16, sy - 0.16, 0.80),
                (row_x - face_dir * 0.16, sy - 0.16, 2.20),
                0.014,
                steel,
                sides=8,
            )

    # Closable sliding troop doors under named pivots (closed by default: X = +0.75 covers
    # the troop opening from -0.50 to +2.00; slide aft by -2.05 m along X to open).
    door_pivots = {}
    for s in (-1, 1):
        side_name = "Port" if s > 0 else "Starboard"
        # Upper and lower exterior slide tracks spanning closed + open travel
        line(f"Door upper track {s}", [(2.05, s * 1.14, 2.26), (-2.42, s * 1.06, 2.22)], 0.022, steel)
        line(f"Door lower track {s}", [(2.05, s * 1.16, 0.78), (-2.42, s * 1.08, 0.80)], 0.024, steel)
        door_start = len(PARTS)
        door_x = 0.76
        door_y = s * 1.16
        # Lower solid half of sliding door (2.52 m wide to seal the cabin opening cleanly)
        box(f"{side_name} troop door lower", (door_x, door_y, 1.10), (2.52, 0.09, 0.66), carc, 0.018)
        # Upper frame & three vertical mullions around two tall cabin door windows
        box(f"{side_name} troop door top rail", (door_x, door_y, 2.15), (2.52, 0.09, 0.18), carc, 0.015)
        for mx in (door_x - 1.18, door_x, door_x + 1.18):
            box(f"{side_name} troop door mullion", (mx, door_y, 1.76), (0.16, 0.09, 0.72), carc, 0.012)
        # Two tinted door windows
        for wx in (door_x - 0.59, door_x + 0.59):
            box(f"{side_name} troop door glass", (wx, door_y, 1.76), (1.02, 0.025, 0.64), glass, 0.0)
        # Door exterior handle
        box(f"{side_name} troop door handle", (door_x + 1.06, door_y + s * 0.055, 1.32), (0.15, 0.03, 0.04), dark, 0.005)
        door_pivots[side_name] = pivot(f"{side_name}TroopDoor_PIVOT", (door_x, door_y, 1.48), PARTS[door_start:])

    # =========================================================================
    # 3. AFT FUSELAGE TRANSITION & TAILBOOM (X = -0.55 to -8.25)
    # =========================================================================
    tail_rings = [
        cross_ring(-0.55, 1.12, 0.68, 2.34, 0.14, 0.16),
        cross_ring(-1.60, 1.04, 0.74, 2.30, 0.16, 0.18),
        cross_ring(-2.65, 0.82, 0.88, 2.20, 0.20, 0.22),
        cross_ring(-3.60, 0.56, 1.04, 2.02, 0.24, 0.24),
        cross_ring(-5.20, 0.42, 1.16, 1.88, 0.26, 0.26),
        cross_ring(-6.80, 0.30, 1.26, 1.76, 0.28, 0.28),
        cross_ring(-8.15, 0.22, 1.34, 1.70, 0.28, 0.28),
    ]
    loft("Aft transition and tailboom", tail_rings, carc, cap_start=True, cap_end=True, smooth=True)

    # Dorsal tail rotor driveshaft fairing along top of tailboom
    loft(
        "Tail driveshaft tunnel",
        [
            cross_ring(-2.20, 0.26, 2.18, 2.48, 0.20, 0.30),
            cross_ring(-3.50, 0.20, 1.98, 2.24, 0.20, 0.30),
            cross_ring(-7.80, 0.13, 1.66, 1.86, 0.20, 0.30),
        ],
        carc_dark,
        cap_start=True,
        cap_end=True,
        smooth=True,
    )

    # =========================================================================
    # 4. ENGINE NACELLES, HIRSS EXHAUSTS & TRANSMISSION DECK
    # =========================================================================
    # Central transmission doghouse & forward fairing
    loft(
        "Main transmission fairing",
        [
            cross_ring(2.35, 0.56, 2.46, 2.72, 0.18, 0.28),
            cross_ring(1.50, 0.68, 2.42, 3.04, 0.16, 0.26),
            cross_ring(0.55, 0.72, 2.40, 3.16, 0.16, 0.26),
            cross_ring(-1.35, 0.64, 2.34, 3.04, 0.18, 0.28),
            cross_ring(-2.35, 0.44, 2.24, 2.66, 0.22, 0.30),
        ],
        carc,
        cap_start=True,
        cap_end=True,
        smooth=True,
    )

    # Twin T700 engine nacelles & HIRSS IR-suppressor exhaust modules
    for s in (-1, 1):
        ey = s * 0.80
        # Rounded nacelle body
        cylinder(f"Engine nacelle {s}", (1.42, ey, 2.76), (-1.22, ey, 2.74), 0.36, carc, r2=0.34, sides=24)
        # Circular intake lip & dark compressor throat
        cylinder(f"Engine intake lip {s}", (1.56, ey, 2.76), (1.38, ey, 2.76), 0.30, carc_dark, r2=0.35, sides=24)
        cylinder(f"Engine intake throat {s}", (1.57, ey, 2.76), (1.40, ey, 2.76), 0.24, dark, sides=20)
        # HIRSS upturned / shrouded exhaust suppressor module at aft end of nacelle
        exhaust = box(f"HIRSS exhaust shroud {s}", (-1.62, ey + s * 0.04, 2.78), (0.95, 0.54, 0.52), carc_dark, 0.06)
        exhaust.rotation_euler.y = -0.10
        # Exhaust baffle vent opening
        baffle = box(f"HIRSS exhaust baffle {s}", (-1.92, ey + s * 0.26, 2.82), (0.48, 0.12, 0.32), dark, 0.02)
        baffle.rotation_euler.z = s * 0.18

    # =========================================================================
    # 5. VERTICAL TAIL PYLON, 20-DEGREE CANTED TAIL ROTOR & HORIZONTAL STABILATOR
    # =========================================================================
    # Swept-back vertical tail pylon (X = -7.60 at base to -9.15 at tip, Z = 1.45 to 4.22)
    loft(
        "Vertical tail pylon",
        [
            [(-7.45, 0.0, 1.48), (-7.95, 0.22, 1.48), (-8.65, 0.14, 1.48), (-8.90, 0.0, 1.48), (-8.65, -0.14, 1.48), (-7.95, -0.22, 1.48)],
            [(-8.05, 0.0, 2.75), (-8.45, 0.19, 2.75), (-9.00, 0.12, 2.75), (-9.20, 0.0, 2.75), (-9.00, -0.12, 2.75), (-8.45, -0.19, 2.75)],
            [(-8.55, 0.0, 4.18), (-8.88, 0.17, 4.18), (-9.28, 0.10, 4.18), (-9.40, 0.0, 4.18), (-9.28, -0.10, 4.18), (-8.88, -0.17, 4.18)],
        ],
        carc,
        cap_start=True,
        cap_end=True,
        smooth=True,
    )
    # Tail rotor gearbox fairing pod at top of pylon (starboard -Y side, canted 20 deg)
    cant_rad = math.radians(20.0)
    tail_hub = Vector((-8.86, -0.34, 3.96))
    # Tail rotor shaft axis: points toward starboard (-Y) and upward (+Z) by 20 degrees
    axis_tr = Vector((0.0, -math.cos(cant_rad), math.sin(cant_rad))).normalized()
    uv("Tail rotor gearbox pod", (-8.86, -0.10, 3.90), (0.34, 0.26, 0.28), carc_dark)
    cylinder("Tail rotor shaft", tail_hub - axis_tr * 0.26, tail_hub + axis_tr * 0.18, 0.065, steel, sides=16)

    # Tail rotor assembly (4 blades in 2 stacked pairs, 3.35 m diameter -> radius 1.68 m)
    tail_start = len(PARTS)
    # Build orthonormal basis (u, v, axis_tr) for tail rotor disc
    u_tr = Vector((1.0, 0.0, 0.0))
    v_tr = axis_tr.cross(u_tr).normalized()
    cylinder("Tail rotor hub spinner", tail_hub - axis_tr * 0.06, tail_hub + axis_tr * 0.14, 0.12, steel, r2=0.07, sides=16)
    for i in range(4):
        ang = i * (math.pi / 2.0) + 0.35
        offset_ax = axis_tr * (0.04 if i % 2 == 0 else -0.02)
        radial = u_tr * math.cos(ang) + v_tr * math.sin(ang)
        chord_dir = -u_tr * math.sin(ang) + v_tr * math.cos(ang)
        p0 = tail_hub + offset_ax + radial * 0.14
        p1 = tail_hub + offset_ax + radial * 1.68
        pts = [
            tuple(p0 - chord_dir * 0.08),
            tuple(p1 - chord_dir * 0.11),
            tuple(p1 + chord_dir * 0.11),
            tuple(p0 + chord_dir * 0.08),
        ]
        plate(f"Tail composite rotor blade {i+1}", pts, 0.022, blade_mat, 0.005)
    # Orient TailRotor_PIVOT so local +Y aligns with axis_tr (cant 20 deg around X)
    tail_rotor = pivot("TailRotor_PIVOT", tuple(tail_hub), PARTS[tail_start:], rot=(cant_rad, 0.0, 0.0))

    # Horizontal Stabilator (single large variable-incidence slab, span 4.37 m)
    stab_y = 2.18
    loft(
        "Horizontal stabilator",
        [
            [(-8.22, -stab_y, 1.41), (-8.52, -stab_y, 1.46), (-9.06, -stab_y, 1.38), (-8.52, -stab_y, 1.35)],
            [(-8.12, 0.0, 1.42), (-8.48, 0.0, 1.49), (-9.12, 0.0, 1.38), (-8.48, 0.0, 1.33)],
            [(-8.22, stab_y, 1.41), (-8.52, stab_y, 1.46), (-9.06, stab_y, 1.38), (-8.52, stab_y, 1.35)],
        ],
        carc,
        cap_start=True,
        cap_end=True,
        smooth=True,
    )

    # =========================================================================
    # 6. MAIN ROTOR MAST, SWASHPLATE & 4 SWEPT-TIP COMPOSITE BLADES
    # =========================================================================
    mast_base = Vector((0.55, 0.0, 3.05))
    mast_top = Vector((0.60, 0.0, 3.92))  # ~3 deg forward mast tilt
    cylinder("Main rotor mast", tuple(mast_base), tuple(mast_top), 0.13, steel, sides=20)
    cylinder("Swashplate ring", (0.58, 0.0, 3.56), (0.585, 0.0, 3.63), 0.34, steel, sides=24)

    rotor_start = len(PARTS)
    hub = Vector((0.60, 0.0, 3.94))
    cylinder("Main rotor hub plate", (hub.x, 0, hub.z - 0.08), (hub.x, 0, hub.z + 0.12), 0.36, steel, r2=0.30, sides=24)
    # Bifilar vibration absorber arms (iconic Black Hawk 4-weight spider on top of hub)
    for i in range(4):
        a = i * (math.pi / 2.0) + 0.785
        arm_end = (hub.x + 0.46 * math.cos(a), 0.46 * math.sin(a), hub.z + 0.10)
        cylinder(f"Bifilar arm {i+1}", (hub.x, 0, hub.z + 0.09), arm_end, 0.036, steel, sides=10)
        cylinder(
            f"Bifilar weight {i+1}",
            (arm_end[0], arm_end[1], arm_end[2] - 0.055),
            (arm_end[0], arm_end[1], arm_end[2] + 0.055),
            0.075,
            dark,
            sides=14,
        )

    # 4 wide-chord UH-60M blades (radius 8.18 m, 20-deg swept tips)
    for i in range(4):
        a = i * (math.pi / 2.0) + 0.38
        ca, sa = math.cos(a), math.sin(a)

        def rpt(rx, ry, rz):
            return (hub.x + rx * ca - ry * sa, rx * sa + ry * ca, hub.z + rz)

        cylinder(f"Main blade grip {i+1}", rpt(0.28, 0, 0.0), rpt(1.02, 0, 0.0), 0.075, steel, sides=12)
        box(f"Main blade damper {i+1}", rpt(0.68, 0.14, -0.02), (0.34, 0.10, 0.10), dark, 0.015)
        cylinder(f"Main pitch link {i+1}", rpt(0.32, -0.15, -0.34), rpt(0.72, -0.16, -0.02), 0.018, silver, sides=10)
        # Wide-chord blade with gentle droop and classic UH-60 swept-back tip
        blade_pts = [
            rpt(0.95, -0.18, 0.01),
            rpt(1.45, -0.26, 0.01),
            rpt(7.35, -0.27, -0.10),
            rpt(8.16, -0.52, -0.16),
            rpt(8.18, -0.08, -0.16),
            rpt(7.42, 0.26, -0.09),
            rpt(1.45, 0.26, 0.02),
            rpt(0.95, 0.18, 0.02),
        ]
        plate(f"Main composite rotor blade {i+1}", blade_pts, 0.036, blade_mat, 0.008)
        line(
            f"Blade leading erosion strip {i+1}",
            [rpt(1.48, -0.265, 0.015), rpt(7.35, -0.275, -0.095), rpt(8.15, -0.51, -0.155)],
            0.012,
            steel,
            bevel_res=2,
        )
    main_rotor = pivot("MainRotor_PIVOT", tuple(hub), PARTS[rotor_start:])

    # =========================================================================
    # 7. MAIN LANDING GEAR & TAILWHEEL (resting at Z = 0.0)
    # =========================================================================
    for s in (-1, 1):
        # Tapered fuselage gear sponson fairing integrated below gunner window
        loft(
            f"Main gear fairing {s}",
            [
                [(2.88, s * 1.10, 0.74), (2.88, s * 1.18, 0.78), (2.88, s * 1.18, 1.00), (2.88, s * 1.10, 1.04)],
                [(2.46, s * 1.10, 0.72), (2.46, s * 1.32, 0.76), (2.46, s * 1.32, 1.02), (2.46, s * 1.10, 1.06)],
                [(2.08, s * 1.10, 0.74), (2.08, s * 1.24, 0.78), (2.08, s * 1.24, 1.00), (2.08, s * 1.10, 1.04)],
            ],
            carc,
            cap_start=True,
            cap_end=True,
            smooth=True,
        )
        # Heavy trailing-arm strut from fuselage down and aft to wheel hub (track = 2.72 m)
        hub_pt = (1.84, s * 1.36, 0.41)
        pivot_pt = (2.52, s * 1.16, 0.84)
        cylinder(f"Main gear trailing arm {s}", pivot_pt, hub_pt, 0.068, carc_dark, r2=0.055, sides=16)
        # Dual-stage oleo shock strut from upper fuselage mount down to trailing arm
        cylinder(f"Main gear shock upper {s}", (2.15, s * 1.10, 1.34), (2.02, s * 1.24, 0.82), 0.056, carc_dark, sides=16)
        cylinder(f"Main gear shock piston {s}", (2.02, s * 1.24, 0.82), (1.92, s * 1.31, 0.50), 0.036, silver, sides=14)
        # Main wheel & tire with beveled tread profile + recessed hub + lug ring (touches Z = 0.0)
        tire_c = cylinder(f"Main tire tread {s}", (1.84, s * 1.25, 0.41), (1.84, s * 1.47, 0.41), 0.41, rubber, sides=32)
        tire_c.modifiers.new("Tire shoulder bevel", "BEVEL").width = 0.045
        cylinder(f"Main wheel rim {s}", (1.84, s * 1.23, 0.41), (1.84, s * 1.49, 0.41), 0.22, carc_dark, sides=24)
        cylinder(f"Main wheel hub {s}", (1.84, s * 1.21, 0.41), (1.84, s * 1.51, 0.41), 0.14, steel, sides=20)
        cylinder(f"Main axle cap {s}", (1.84, s * 1.19, 0.41), (1.84, s * 1.53, 0.41), 0.065, dark, sides=14)

    # Aft-raked tailwheel (wheelbase ~8.85 m -> tailwheel at X = -7.01, Z = 0.22)
    cylinder("Tailwheel oleo strut", (-6.42, 0.0, 1.24), (-6.88, 0.0, 0.44), 0.048, carc_dark, sides=14)
    cylinder("Tailwheel piston", (-6.88, 0.0, 0.44), (-7.01, 0.0, 0.22), 0.030, silver, sides=12)
    cylinder("Tailwheel fork", (-6.92, -0.07, 0.34), (-7.01, -0.07, 0.22), 0.018, steel, sides=10)
    cylinder("Tailwheel fork R", (-6.92, 0.07, 0.34), (-7.01, 0.07, 0.22), 0.018, steel, sides=10)
    tw = cylinder("Tailwheel tire", (-7.01, -0.065, 0.22), (-7.01, 0.065, 0.22), 0.22, rubber, sides=24)
    tw.modifiers.new("Tailwheel bevel", "BEVEL").width = 0.02
    cylinder("Tailwheel hub", (-7.01, -0.075, 0.22), (-7.01, 0.075, 0.22), 0.10, steel, sides=16)

    # =========================================================================
    # 8. DUAL M134 7.62 MM MINIGUNS IN FORWARD GUNNER WINDOWS
    # =========================================================================
    left_gun, left_barrels = build_m134_minigun(+1, (2.36, 1.24, 1.38), steel, dark, brass, carc_dark)
    right_gun, right_barrels = build_m134_minigun(-1, (2.36, -1.24, 1.38), steel, dark, brass, carc_dark)

    # =========================================================================
    # 9. FLIGHT CREW (2 PILOTS + 2 M134 DOOR GUNNERS)
    # =========================================================================
    import blackhawk_crew

    blackhawk_crew.build_blackhawk_crew(sys.modules[__name__], dark, steel)

    # =========================================================================
    # 10. ANTENNAS, COUNTERMEASURES, NAV LIGHTS & SUBDUED ARMY MARKINGS
    # =========================================================================
    # Towel-bar HF/FM antennas along starboard/port tailboom
    for s in (-1, 1):
        line(
            f"Tailboom towel-bar antenna {s}",
            [(-4.20, s * 0.49, 1.48), (-4.32, s * 0.62, 1.48), (-6.05, s * 0.45, 1.48), (-6.15, s * 0.34, 1.48)],
            0.012,
            dark,
            bevel_res=2,
        )
        # Chaff / flare countermeasure dispenser box on aft transition
        box(f"Chaff dispenser {s}", (-3.15, s * 0.72, 1.56), (0.34, 0.16, 0.26), carc_dark, 0.018)
        # Position lights on nose/cabin sides
        uv(f"Nav light {s}", (2.40, s * 1.24, 2.26), (0.045, 0.032, 0.032), nav_red if s > 0 else nav_green)

        # Subdued "UNITED STATES ARMY" tailboom lettering angled cleanly along the tailboom taper
        # Tailboom tapers from y=0.56 at x=-3.60 to y=0.30 at x=-6.80 -> dy/dx = 0.08125 (4.65 deg)
        taper_ang = math.atan2(0.26, 3.20)
        bpy.ops.object.text_add(location=(-5.15, s * 0.448, 1.54))
        t = bpy.context.object
        t.name = f"Subdued Army lettering {s}"
        t.data.body = "UNITED STATES ARMY"
        t.data.size = 0.19
        t.data.extrude = 0.002
        t.data.align_x = "CENTER"
        t.rotation_euler = (math.pi / 2, 0.0, (math.pi + taper_ang) if s > 0 else -taper_ang)
        t.data.materials.append(stencil)
        bpy.ops.object.convert(target="MESH")
        t.select_set(False)
        PARTS.append(t)

        # Subdued generic tail serial "RF 060" proud of the vertical pylon surface
        bpy.ops.object.text_add(location=(-8.48, s * 0.205, 2.48))
        ts = bpy.context.object
        ts.name = f"Subdued tail serial {s}"
        ts.data.body = "RF 060"
        ts.data.size = 0.16
        ts.data.extrude = 0.002
        ts.data.align_x = "CENTER"
        ts.rotation_euler = (math.pi / 2, 0.0, math.pi if s > 0 else 0.0)
        ts.data.materials.append(stencil)
        bpy.ops.object.convert(target="MESH")
        ts.select_set(False)
        PARTS.append(ts)

    # Dorsal & belly blade antennas + anti-collision strobe on tail fin top
    line("Dorsal blade antenna", [(-3.65, 0.0, 2.24), (-3.78, 0.0, 2.66)], 0.018, dark, bevel_res=2)
    line("Belly blade antenna", [(-4.40, 0.0, 1.12), (-4.52, 0.0, 0.72)], 0.018, dark, bevel_res=2)
    uv("Tail strobe light", (-8.98, 0.0, 4.24), (0.045, 0.045, 0.06), nav_red)

    # Root pivot
    roots = [obj for obj in PARTS if obj.parent is None]
    root = pivot("UH60_BlackHawk_ART_ROOT", (0, 0, 0), roots)
    return {
        "root": root,
        "main_rotor": main_rotor,
        "tail_rotor": tail_rotor,
        "port_door": door_pivots["Port"],
        "starboard_door": door_pivots["Starboard"],
        "port_gun": left_gun,
        "port_barrels": left_barrels,
        "starboard_gun": right_gun,
        "starboard_barrels": right_barrels,
    }


def aim(obj, point):
    obj.rotation_euler = (Vector(point) - obj.location).to_track_quat("-Z", "Y").to_euler()


def studio():
    floor = material("Studio blue graphite", (0.042, 0.061, 0.075), 0.1, 0.73)
    bpy.ops.mesh.primitive_plane_add(size=500)
    finish(bpy.context.object, floor, part=False)
    bpy.context.object.name = "STUDIO ground"
    bpy.context.object.location.z = -0.005

    world = bpy.data.worlds.new("Soft blue studio")
    bpy.context.scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.14, 0.18, 0.23, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.50

    for name, loc, power, size, color in [
        ("Key softbox", (9, -10, 13), 3200, 9, (1, 0.90, 0.76)),
        ("Cool fill", (4, 11, 9), 2600, 8, (0.68, 0.82, 1)),
        ("Rim softbox", (-11, -4, 12), 3400, 7, (0.80, 0.89, 1)),
        ("Cabin fill", (6, 8, 3.2), 950, 4, (1, 0.95, 0.86)),
        ("Starboard fill", (6, -8, 3.2), 950, 4, (1, 0.95, 0.86)),
    ]:
        data = bpy.data.lights.new(name, "AREA")
        data.energy, data.shape, data.size, data.color = power, "DISK", size, color
        obj = bpy.data.objects.new(name, data)
        bpy.context.collection.objects.link(obj)
        obj.location = loc
        aim(obj, (-0.5, 0, 1.8))

    data = bpy.data.cameras.new("Review camera")
    camera = bpy.data.objects.new("Review camera", data)
    bpy.context.collection.objects.link(camera)
    camera.location = (15, 20, 9.5)
    aim(camera, (-1.0, 0, 2.1))
    data.type = "ORTHO"
    data.ortho_scale = 22.0

    scene = bpy.context.scene
    scene.camera = camera
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 24
    scene.cycles.use_denoising = True
    prefs = bpy.context.preferences.addons["cycles"].preferences
    try:
        prefs.compute_device_type = "OPTIX"
        prefs.get_devices()
        gpu = [d for d in prefs.devices if d.type == "OPTIX"]
        for d in prefs.devices:
            d.use = d in gpu
        if gpu:
            scene.cycles.device = "GPU"
    except (TypeError, RuntimeError):
        pass

    scene.render.resolution_x = 1500
    scene.render.resolution_y = 1000
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.view_settings.view_transform = "AgX"
    scene.render.film_transparent = False
    return scene, camera


def collect_subtree(root_obj):
    out = [root_obj]
    for child in root_obj.children:
        out.extend(collect_subtree(child))
    return out


def export_ue_parts(rig):
    """Export 7 single-mesh modular GLB parts with baked PBR base colors for Unreal Engine."""
    ue_dir = ROOT / "Intermediate/RiverfrontSources/BlackHawk"
    ue_dir.mkdir(parents=True, exist_ok=True)

    # Detach procedural Blender-only noise/bump nodes from Principled BSDF so glTF exports
    # the true CARC olive drab / trim base colors instead of falling back to white (1,1,1).
    # Keep image-textured crew materials (ShaderNodeTexImage) untouched.
    for mat in bpy.data.materials:
        if not mat.use_nodes or not mat.node_tree:
            continue
        bsdf = mat.node_tree.nodes.get("Principled BSDF")
        if not bsdf:
            continue
        for link in list(bsdf.inputs["Base Color"].links):
            if link.from_node.type != "TEX_IMAGE":
                mat.node_tree.links.remove(link)
        for link in list(bsdf.inputs["Normal"].links):
            if link.from_node.type == "BUMP":
                mat.node_tree.links.remove(link)

    moving_pivots = {
        "SM_BlackHawkMainRotor": rig["main_rotor"],
        "SM_BlackHawkTailRotor": rig["tail_rotor"],
        "SM_BlackHawkDoorPort": rig["port_door"],
        "SM_BlackHawkDoorStarboard": rig["starboard_door"],
        "SM_BlackHawkMinigunPort": rig["port_gun"],
        "SM_BlackHawkMinigunStarboard": rig["starboard_gun"],
    }
    moving_objects = set()
    for piv in moving_pivots.values():
        moving_objects.update(collect_subtree(piv))

    deps = bpy.context.evaluated_depsgraph_get()

    def export_joined(name, objs, pivot_obj=None):
        """Bake modifiers, transform into pivot-local space, join into ONE mesh, and export GLB."""
        inv_pivot = pivot_obj.matrix_world.inverted() if pivot_obj is not None else Matrix.Identity(4)
        temp_objs = []
        for o in objs:
            if o.type != "MESH" or not o.data or len(o.data.polygons) == 0:
                continue
            eval_obj = o.evaluated_get(deps)
            mesh_data = bpy.data.meshes.new_from_object(
                eval_obj, preserve_all_data_layers=True, depsgraph=deps
            )
            # Bake pivot-local transform directly into vertices so the joined mesh sits at origin
            mesh_data.transform(inv_pivot @ o.matrix_world)
            tmp = bpy.data.objects.new(f"__UE_{name}_{len(temp_objs)}", mesh_data)
            bpy.context.scene.collection.objects.link(tmp)
            temp_objs.append(tmp)

        if not temp_objs:
            raise RuntimeError(f"No mesh geometry found for UE part {name}")

        bpy.ops.object.select_all(action="DESELECT")
        for t in temp_objs:
            t.select_set(True)
        bpy.context.view_layer.objects.active = temp_objs[0]
        if len(temp_objs) > 1:
            bpy.ops.object.join()
        joined = bpy.context.active_object
        joined.name = name
        joined.data.name = name

        bpy.ops.export_scene.gltf(
            filepath=str(ue_dir / f"{name}.glb"),
            use_selection=True,
            export_format="GLB",
            export_apply=True,
            export_animations=False,
            export_materials="EXPORT",
        )
        mesh_to_remove = joined.data
        bpy.data.objects.remove(joined, do_unlink=True)
        bpy.data.meshes.remove(mesh_to_remove, do_unlink=True)

    # 1) Static hull + crew + gear + interior (everything not under a moving pivot)
    hull_objs = [o for o in PARTS if o not in moving_objects and o != rig["root"]]
    export_joined("SM_BlackHawkHull", hull_objs, None)

    # 2) Each moving assembly joined at its own pivot origin
    pivot_manifest = {}
    for name, piv in moving_pivots.items():
        pivot_manifest[name] = {
            "location_m": [round(v, 4) for v in piv.location],
            "rotation_deg": [round(math.degrees(v), 2) for v in piv.rotation_euler],
        }
        export_joined(name, collect_subtree(piv), piv)

    (ue_dir / "blackhawk-ue-pivots.json").write_text(
        json.dumps(pivot_manifest, indent=2) + "\n", encoding="utf-8"
    )
    print(f"Exported {len(moving_pivots) + 1} single-mesh UE GLBs to {ue_dir}", flush=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--turntable", action="store_true")
    parser.add_argument("--fast-review", action="store_true", help="Use Eevee for stills too")
    parser.add_argument("--frames", type=int, default=72)
    parser.add_argument("--export-ue-parts", action="store_true", help="Export modular GLBs for Unreal")
    parser.add_argument("--ue-only", action="store_true", help="Only export modular UE GLBs and exit")
    args = parser.parse_args()

    ASSETS.mkdir(parents=True, exist_ok=True)
    REVIEW.mkdir(parents=True, exist_ok=True)

    rig = build()
    root = rig["root"]
    main_rotor = rig["main_rotor"]
    tail_rotor = rig["tail_rotor"]
    port_door = rig["port_door"]
    starboard_door = rig["starboard_door"]
    bpy.context.preferences.filepaths.save_version = 0

    if args.ue_only:
        export_ue_parts(rig)
        return

    # Export clean combined GLB (aircraft + crew + M134s, doors closed by default, no studio)
    bpy.ops.object.select_all(action="DESELECT")
    for obj in PARTS:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = root
    bpy.ops.export_scene.gltf(
        filepath=str(ASSETS / "UH60_BlackHawk.glb"),
        use_selection=True,
        export_format="GLB",
        export_apply=True,
        export_animations=False,
        export_materials="EXPORT",
    )

    if args.export_ue_parts:
        export_ue_parts(rig)

    scene, camera = studio()
    if args.fast_review:
        scene.render.engine = "BLENDER_EEVEE"
        scene.eevee.taa_render_samples = 64

    bpy.ops.wm.save_as_mainfile(filepath=str(ASSETS / "UH60_BlackHawk.blend"))

    stats = {
        "revision": 2,
        "variant": "US Army UH-60M/L Black Hawk troop transport with closable sliding doors and dual M134 7.62mm Miniguns",
        "objects": len(PARTS),
        "mesh_triangles": sum(
            sum(len(p.vertices) - 2 for p in o.data.polygons)
            for o in PARTS
            if o.type == "MESH"
        ),
        "coordinates": "metres, +X nose, +Y port, +Z up; GLB exporter converts to glTF Y-up",
        "pivots": [
            "UH60_BlackHawk_ART_ROOT",
            "MainRotor_PIVOT",
            "TailRotor_PIVOT",
            "PortTroopDoor_PIVOT",
            "StarboardTroopDoor_PIVOT",
            "PortMinigun_PIVOT",
            "PortMinigun_BARREL_PIVOT",
            "StarboardMinigun_PIVOT",
            "StarboardMinigun_BARREL_PIVOT",
        ],
        "status": "Closed-door baseline with animated door pivots and modular UE part exports.",
    }
    (ASSETS / "model-info.json").write_text(json.dumps(stats, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(stats), flush=True)

    # Render closed-door inspection stills + open-door cabin still
    views = [
        ("blackhawk-hero", (15, 20, 9.5), 22.0, (-1.0, 0.0, 2.0), False),
        ("blackhawk-side", (-1.0, 25, 4.5), 21.0, (-1.0, 0.0, 2.0), False),
        ("blackhawk-rear", (-19, -16, 9.5), 22.0, (-1.2, 0.0, 2.0), False),
        ("blackhawk-minigun-detail", (6.5, 9.5, 2.6), 4.8, (2.2, 0.9, 1.45), False),
        ("blackhawk-cabin-detail", (4.5, 11.5, 3.0), 7.2, (1.6, 0.3, 1.55), True),
    ]
    base_door_x = port_door.location.x
    for name, loc, scale, target, open_doors in views:
        slide = -2.18 if open_doors else 0.0
        port_door.location.x = base_door_x + slide
        starboard_door.location.x = base_door_x + slide
        bpy.context.view_layer.update()
        camera.location = loc
        camera.data.ortho_scale = scale
        aim(camera, target)
        scene.render.filepath = str(REVIEW / f"{name}.png")
        bpy.ops.render.render(write_still=True)
        print(f"Rendered {name}", flush=True)

    # Reset doors closed
    port_door.location.x = base_door_x
    starboard_door.location.x = base_door_x
    bpy.context.view_layer.update()

    if args.turntable:
        frames = ROOT / "Intermediate/BlackHawkTurntableFrames"
        frames.mkdir(parents=True, exist_ok=True)
        scene.render.resolution_x = 1152
        scene.render.resolution_y = 768
        scene.render.engine = "BLENDER_EEVEE"
        scene.eevee.taa_render_samples = 24
        camera.data.ortho_scale = 22.5
        for i in range(args.frames):
            a = 0.90 + i * math.tau / args.frames
            camera.location = (-1.0 + 25 * math.cos(a), 25 * math.sin(a), 9.5)
            aim(camera, (-1.0, 0.0, 2.0))
            main_rotor.rotation_euler.z = i * 0.10
            tail_rotor.rotation_euler.y = i * 0.22
            scene.render.filepath = str(frames / f"frame-{i:04d}.png")
            bpy.ops.render.render(write_still=True)
            if i % 12 == 0:
                print(f"Turntable {i+1}/{args.frames}", flush=True)

    print("Black Hawk art generation complete", flush=True)


if __name__ == "__main__":
    main()
