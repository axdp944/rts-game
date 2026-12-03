"""Generate AAA 3D Cycles Volumetric Explosion Flipbooks + Shockwave Ring + Blast Crater.

Uses Blender 5.3.0 OpenVDB (`MESH_TO_VOLUME` + multi-scale `VOLUME_DISPLACE`) driven by a
unified 3D ballistic/buoyant multi-plume explosion simulation, shaded with Cycles
`Principled Volume` (sharp cauliflower density carving + 3D domain-warped 3800 K incandescent
blackbody fire + crisp sunlit self-shadowed soot & earth dust) with OpenImageDenoise.

Outputs (under Intermediate/RiverfrontSources/Effects/):
  - T_Explosion_Fireball_6x6.png  (3072x3072 RGBA, 36 x 512x512 frames: AT-4 / RPG / Vehicle blast)
  - T_Explosion_DirtPlume_6x6.png (3072x3072 RGBA, 36 x 512x512 frames: 40mm / Frag / Ground hit)
  - T_Explosion_ShockRing.png     (1024x1024 RGBA supersonic ground shockwave dust ring)
  - T_Explosion_Crater.png        (1024x1024 RGBA persistent charred blast scorch/crater)
"""

import argparse
import math
import random
import time
from pathlib import Path

import bpy
import numpy as np
from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
OUT_DIR = ROOT / "Intermediate/RiverfrontSources/Effects"
PREVIEW_DIR = OUT_DIR / "Previews"


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 14
    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = 0.04
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = 3
    scene.cycles.diffuse_bounces = 1
    scene.cycles.glossy_bounces = 0
    scene.cycles.transmission_bounces = 0
    scene.cycles.volume_bounces = 1
    scene.cycles.transparent_max_bounces = 3
    scene.cycles.volume_step_rate = 0.72
    scene.cycles.volume_max_steps = 128
    scene.render.film_transparent = True
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.image_settings.color_depth = "8"
    scene.view_settings.view_transform = "AgX"
    try:
        scene.view_settings.look = "AgX - High Contrast"
    except Exception:
        scene.view_settings.look = "None"
    scene.view_settings.exposure = 0.20
    return scene


def setup_lighting_and_camera(scene, res_px, cam_dist, cam_z, look_z, ortho_scale):
    # Strong crisp daylight Sun matching Riverfront's directional light for dramatic 3D cauliflower self-shadowing!
    bpy.ops.object.light_add(type="SUN", location=(7.0, -6.0, 10.0))
    sun = bpy.context.active_object
    sun.data.energy = 11.5
    sun.data.color = (1.0, 0.94, 0.85)
    sun.data.angle = math.radians(2.2)
    sun.rotation_euler = (math.radians(44.0), math.radians(16.0), math.radians(-42.0))

    # Cool sky fill from opposite hemisphere so shadowed smoke pockets keep subtle depth
    bpy.ops.object.light_add(type="SUN", location=(-6.0, 5.0, 4.0))
    fill = bpy.context.active_object
    fill.data.energy = 1.6
    fill.data.color = (0.64, 0.78, 1.0)
    fill.rotation_euler = (math.radians(68.0), math.radians(-18.0), math.radians(135.0))

    world = bpy.data.worlds.new("ExpWorld")
    scene.world = world
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.18, 0.22, 0.28, 1.0)
        bg.inputs["Strength"].default_value = 0.35

    bpy.ops.object.camera_add(location=(0.0, -cam_dist, cam_z))
    cam = bpy.context.active_object
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = ortho_scale
    cam.data.clip_start = 0.1
    cam.data.clip_end = 100.0
    dz = look_z - cam_z
    dy = cam_dist
    pitch = math.atan2(dz, dy) + math.pi * 0.5
    cam.rotation_euler = (pitch, 0.0, 0.0)
    scene.camera = cam
    scene.render.resolution_x = res_px
    scene.render.resolution_y = res_px
    scene.render.resolution_percentage = 100
    return cam


def build_fireball_material():
    """Sharp AAA pyroclastic volume: crisp cauliflower black/charcoal smoke + raging 3800K blackbody flame tongues."""
    mat = bpy.data.materials.new("M_VolFireball")
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    pv = nt.nodes.new("ShaderNodeVolumePrincipled")
    nt.links.new(pv.outputs["Volume"], out.inputs["Volume"])

    n_density_scale = nt.nodes.new("ShaderNodeValue")
    n_density_scale.name = "DensityScale"
    n_density_scale.outputs[0].default_value = 30.0

    n_fire_amount = nt.nodes.new("ShaderNodeValue")
    n_fire_amount.name = "FireAmount"
    n_fire_amount.outputs[0].default_value = 14.0

    n_fire_temp = nt.nodes.new("ShaderNodeValue")
    n_fire_temp.name = "FireTemp"
    n_fire_temp.outputs[0].default_value = 3400.0

    n_fire_thresh = nt.nodes.new("ShaderNodeValue")
    n_fire_thresh.name = "FireThresh"
    n_fire_thresh.outputs[0].default_value = 0.38

    n_noise_z = nt.nodes.new("ShaderNodeValue")
    n_noise_z.name = "NoiseShiftZ"
    n_noise_z.outputs[0].default_value = 0.0

    n_noise_w = nt.nodes.new("ShaderNodeValue")
    n_noise_w.name = "NoiseTimeW"
    n_noise_w.outputs[0].default_value = 0.0

    attr_d = nt.nodes.new("ShaderNodeAttribute")
    attr_d.attribute_name = "density"

    texcoord = nt.nodes.new("ShaderNodeTexCoord")
    comb_shift = nt.nodes.new("ShaderNodeCombineXYZ")
    nt.links.new(n_noise_z.outputs[0], comb_shift.inputs["Z"])
    pos_shift = nt.nodes.new("ShaderNodeVectorMath")
    pos_shift.operation = "SUBTRACT"
    nt.links.new(texcoord.outputs["Object"], pos_shift.inputs[0])
    nt.links.new(comb_shift.outputs["Vector"], pos_shift.inputs[1])

    # 4D swirling turbulence warp
    noise_warp = nt.nodes.new("ShaderNodeTexNoise")
    noise_warp.noise_dimensions = "4D"
    noise_warp.inputs["Scale"].default_value = 1.45
    noise_warp.inputs["Detail"].default_value = 8.0
    noise_warp.inputs["Roughness"].default_value = 0.65
    nt.links.new(pos_shift.outputs["Vector"], noise_warp.inputs["Vector"])
    nt.links.new(n_noise_w.outputs[0], noise_warp.inputs["W"])

    warp_scale = nt.nodes.new("ShaderNodeVectorMath")
    warp_scale.operation = "SCALE"
    warp_scale.inputs["Scale"].default_value = 0.58
    nt.links.new(noise_warp.outputs["Color"], warp_scale.inputs[0])

    warped_pos = nt.nodes.new("ShaderNodeVectorMath")
    warped_pos.operation = "ADD"
    nt.links.new(pos_shift.outputs["Vector"], warped_pos.inputs[0])
    nt.links.new(warp_scale.outputs["Vector"], warped_pos.inputs[1])

    # Crisp high-detail cauliflower billow noise + Voronoi puffs combined!
    noise_billow = nt.nodes.new("ShaderNodeTexNoise")
    noise_billow.noise_dimensions = "4D"
    noise_billow.inputs["Scale"].default_value = 2.85
    noise_billow.inputs["Detail"].default_value = 12.0
    noise_billow.inputs["Roughness"].default_value = 0.70
    nt.links.new(warped_pos.outputs["Vector"], noise_billow.inputs["Vector"])
    nt.links.new(n_noise_w.outputs[0], noise_billow.inputs["W"])

    vor = nt.nodes.new("ShaderNodeTexVoronoi")
    vor.voronoi_dimensions = "4D"
    vor.feature = "F1"
    vor.inputs["Scale"].default_value = 2.2
    nt.links.new(warped_pos.outputs["Vector"], vor.inputs["Vector"])
    nt.links.new(n_noise_w.outputs[0], vor.inputs["W"])

    # Inverted Voronoi gives bulbous convex cauliflower domes (1 - F1)
    vor_inv = nt.nodes.new("ShaderNodeMath")
    vor_inv.operation = "SUBTRACT"
    vor_inv.inputs[0].default_value = 1.0
    nt.links.new(vor.outputs["Distance"], vor_inv.inputs[1])

    # Blend 62% FBM billow + 38% convex Voronoi cauliflower domes
    mix_shape = nt.nodes.new("ShaderNodeMix")
    mix_shape.data_type = "FLOAT"
    mix_shape.inputs["Factor"].default_value = 0.38
    nt.links.new(noise_billow.outputs["Fac"], mix_shape.inputs["A"])
    nt.links.new(vor_inv.outputs["Value"], mix_shape.inputs["B"])

    # SHARP cauliflower cutoff (0.34..0.54) -> crisp opaque pyroclastic puffs instead of blurry fog!
    d_base = nt.nodes.new("ShaderNodeMath")
    d_base.operation = "MULTIPLY"
    nt.links.new(attr_d.outputs["Fac"], d_base.inputs[0])
    nt.links.new(mix_shape.outputs["Result"], d_base.inputs[1])

    d_sharp = nt.nodes.new("ShaderNodeMapRange")
    d_sharp.inputs["From Min"].default_value = 0.16
    d_sharp.inputs["From Max"].default_value = 0.44
    d_sharp.inputs["To Min"].default_value = 0.0
    d_sharp.inputs["To Max"].default_value = 1.0
    nt.links.new(d_base.outputs["Value"], d_sharp.inputs["Value"])

    d_final = nt.nodes.new("ShaderNodeMath")
    d_final.operation = "MULTIPLY"
    nt.links.new(d_sharp.outputs["Result"], d_final.inputs[0])
    nt.links.new(n_density_scale.outputs[0], d_final.inputs[1])
    nt.links.new(d_final.outputs["Value"], pv.inputs["Density"])

    # Rich sunlit charcoal/grey diesel soot (high contrast between lit outer curls & dark crevices!)
    smoke_ramp = nt.nodes.new("ShaderNodeValToRGB")
    smoke_ramp.color_ramp.elements[0].position = 0.22
    smoke_ramp.color_ramp.elements[0].color = (0.035, 0.033, 0.032, 1.0)
    e_mid = smoke_ramp.color_ramp.elements.new(0.55)
    e_mid.color = (0.14, 0.13, 0.125, 1.0)
    smoke_ramp.color_ramp.elements[2].position = 0.85
    smoke_ramp.color_ramp.elements[2].color = (0.38, 0.35, 0.32, 1.0)
    nt.links.new(mix_shape.outputs["Result"], smoke_ramp.inputs["Fac"])
    nt.links.new(smoke_ramp.outputs["Color"], pv.inputs["Color"])
    pv.inputs["Anisotropy"].default_value = 0.34

    # Raging turbulent fire veins: combine density with high-contrast noise so dark soot tendrils
    # carve dramatically across the bright incandescent fireball!
    fire_noise = nt.nodes.new("ShaderNodeTexNoise")
    fire_noise.noise_dimensions = "4D"
    fire_noise.inputs["Scale"].default_value = 2.1
    fire_noise.inputs["Detail"].default_value = 9.0
    fire_noise.inputs["Roughness"].default_value = 0.68
    nt.links.new(warped_pos.outputs["Vector"], fire_noise.inputs["Vector"])
    nt.links.new(n_noise_w.outputs[0], fire_noise.inputs["W"])

    fire_field = nt.nodes.new("ShaderNodeMath")
    fire_field.operation = "MULTIPLY"
    nt.links.new(fire_noise.outputs["Fac"], fire_field.inputs[0])
    nt.links.new(attr_d.outputs["Fac"], fire_field.inputs[1])

    fire_sub = nt.nodes.new("ShaderNodeMath")
    fire_sub.operation = "SUBTRACT"
    nt.links.new(fire_field.outputs["Value"], fire_sub.inputs[0])
    nt.links.new(n_fire_thresh.outputs[0], fire_sub.inputs[1])

    fire_clamp = nt.nodes.new("ShaderNodeMapRange")
    fire_clamp.inputs["From Min"].default_value = 0.0
    fire_clamp.inputs["From Max"].default_value = 0.24
    fire_clamp.inputs["To Min"].default_value = 0.0
    fire_clamp.inputs["To Max"].default_value = 1.0
    nt.links.new(fire_sub.outputs["Value"], fire_clamp.inputs["Value"])

    fire_pow = nt.nodes.new("ShaderNodeMath")
    fire_pow.operation = "POWER"
    fire_pow.inputs[1].default_value = 1.65
    nt.links.new(fire_clamp.outputs["Result"], fire_pow.inputs[0])

    bb_strength = nt.nodes.new("ShaderNodeMath")
    bb_strength.operation = "MULTIPLY"
    nt.links.new(fire_pow.outputs["Value"], bb_strength.inputs[0])
    nt.links.new(n_fire_amount.outputs[0], bb_strength.inputs[1])

    # Crisp temperature gradient: deep crimson-orange fire edges -> blazing golden-yellow core!
    temp_mod = nt.nodes.new("ShaderNodeMapRange")
    temp_mod.inputs["From Min"].default_value = 0.0
    temp_mod.inputs["From Max"].default_value = 1.0
    temp_mod.inputs["To Min"].default_value = 0.36
    temp_mod.inputs["To Max"].default_value = 1.12
    nt.links.new(fire_clamp.outputs["Result"], temp_mod.inputs["Value"])

    temp_mul = nt.nodes.new("ShaderNodeMath")
    temp_mul.operation = "MULTIPLY"
    nt.links.new(n_fire_temp.outputs[0], temp_mul.inputs[0])
    nt.links.new(temp_mod.outputs["Result"], temp_mul.inputs[1])

    bb_node = nt.nodes.new("ShaderNodeBlackbody")
    nt.links.new(temp_mul.outputs["Value"], bb_node.inputs["Temperature"])
    nt.links.new(bb_node.outputs["Color"], pv.inputs["Emission Color"])
    nt.links.new(bb_strength.outputs["Value"], pv.inputs["Emission Strength"])

    return mat


def build_dirt_plume_material():
    """Sharp AAA 40mm / Frag / RPG ground impact: towering dense dark earth + sunlit tan dust geyser + sharp base flash."""
    mat = bpy.data.materials.new("M_VolDirtPlume")
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    pv = nt.nodes.new("ShaderNodeVolumePrincipled")
    nt.links.new(pv.outputs["Volume"], out.inputs["Volume"])

    n_density_scale = nt.nodes.new("ShaderNodeValue")
    n_density_scale.name = "DensityScale"
    n_density_scale.outputs[0].default_value = 28.0

    n_fire_amount = nt.nodes.new("ShaderNodeValue")
    n_fire_amount.name = "FireAmount"
    n_fire_amount.outputs[0].default_value = 0.0

    n_noise_z = nt.nodes.new("ShaderNodeValue")
    n_noise_z.name = "NoiseShiftZ"
    n_noise_z.outputs[0].default_value = 0.0

    n_noise_w = nt.nodes.new("ShaderNodeValue")
    n_noise_w.name = "NoiseTimeW"
    n_noise_w.outputs[0].default_value = 0.0

    attr_d = nt.nodes.new("ShaderNodeAttribute")
    attr_d.attribute_name = "density"

    texcoord = nt.nodes.new("ShaderNodeTexCoord")
    sep_xyz = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(texcoord.outputs["Object"], sep_xyz.inputs["Vector"])

    comb_shift = nt.nodes.new("ShaderNodeCombineXYZ")
    nt.links.new(n_noise_z.outputs[0], comb_shift.inputs["Z"])
    pos_shift = nt.nodes.new("ShaderNodeVectorMath")
    pos_shift.operation = "SUBTRACT"
    nt.links.new(texcoord.outputs["Object"], pos_shift.inputs[0])
    nt.links.new(comb_shift.outputs["Vector"], pos_shift.inputs[1])

    # Vertically elongated gritty earth/dust streak coordinates
    stretch = nt.nodes.new("ShaderNodeVectorMath")
    stretch.operation = "MULTIPLY"
    stretch.inputs[1].default_value = (1.55, 1.55, 0.72)
    nt.links.new(pos_shift.outputs["Vector"], stretch.inputs[0])

    noise_dirt = nt.nodes.new("ShaderNodeTexNoise")
    noise_dirt.noise_dimensions = "4D"
    noise_dirt.inputs["Scale"].default_value = 3.0
    noise_dirt.inputs["Detail"].default_value = 6.0
    noise_dirt.inputs["Roughness"].default_value = 0.72
    nt.links.new(stretch.outputs["Vector"], noise_dirt.inputs["Vector"])
    nt.links.new(n_noise_w.outputs[0], noise_dirt.inputs["W"])

    vor = nt.nodes.new("ShaderNodeTexVoronoi")
    vor.voronoi_dimensions = "4D"
    vor.feature = "F1"
    vor.inputs["Scale"].default_value = 2.6
    nt.links.new(stretch.outputs["Vector"], vor.inputs["Vector"])
    nt.links.new(n_noise_w.outputs[0], vor.inputs["W"])

    vor_inv = nt.nodes.new("ShaderNodeMath")
    vor_inv.operation = "SUBTRACT"
    vor_inv.inputs[0].default_value = 1.0
    nt.links.new(vor.outputs["Distance"], vor_inv.inputs[1])

    mix_d = nt.nodes.new("ShaderNodeMix")
    mix_d.data_type = "FLOAT"
    mix_d.inputs["Factor"].default_value = 0.35
    nt.links.new(noise_dirt.outputs["Fac"], mix_d.inputs["A"])
    nt.links.new(vor_inv.outputs["Value"], mix_d.inputs["B"])

    d_mul = nt.nodes.new("ShaderNodeMath")
    d_mul.operation = "MULTIPLY"
    nt.links.new(attr_d.outputs["Fac"], d_mul.inputs[0])
    nt.links.new(mix_d.outputs["Result"], d_mul.inputs[1])

    # Crisp opaque earth/dust plume silhouette
    d_sharp = nt.nodes.new("ShaderNodeMapRange")
    d_sharp.inputs["From Min"].default_value = 0.16
    d_sharp.inputs["From Max"].default_value = 0.45
    d_sharp.inputs["To Min"].default_value = 0.0
    d_sharp.inputs["To Max"].default_value = 1.0
    nt.links.new(d_mul.outputs["Value"], d_sharp.inputs["Value"])

    d_final = nt.nodes.new("ShaderNodeMath")
    d_final.operation = "MULTIPLY"
    nt.links.new(d_sharp.outputs["Result"], d_final.inputs[0])
    nt.links.new(n_density_scale.outputs[0], d_final.inputs[1])
    nt.links.new(d_final.outputs["Value"], pv.inputs["Density"])

    # Rich gritty military HE dirt geyser: dark soot & wet clods -> warm brown earth -> sunlit tan dust crests
    dirt_ramp = nt.nodes.new("ShaderNodeValToRGB")
    dirt_ramp.color_ramp.elements[0].position = 0.18
    dirt_ramp.color_ramp.elements[0].color = (0.055, 0.048, 0.042, 1.0)
    e_mid = dirt_ramp.color_ramp.elements.new(0.48)
    e_mid.color = (0.28, 0.21, 0.145, 1.0)
    dirt_ramp.color_ramp.elements[2].position = 0.82
    dirt_ramp.color_ramp.elements[2].color = (0.64, 0.54, 0.42, 1.0)
    nt.links.new(mix_d.outputs["Result"], dirt_ramp.inputs["Fac"])
    nt.links.new(dirt_ramp.outputs["Color"], pv.inputs["Color"])
    pv.inputs["Anisotropy"].default_value = 0.26

    # Sharp incandescent orange-white base detonation flash localized near Z < 1.35 m
    z_mask = nt.nodes.new("ShaderNodeMapRange")
    z_mask.inputs["From Min"].default_value = 0.0
    z_mask.inputs["From Max"].default_value = 1.45
    z_mask.inputs["To Min"].default_value = 1.0
    z_mask.inputs["To Max"].default_value = 0.0
    nt.links.new(sep_xyz.outputs["Z"], z_mask.inputs["Value"])

    flash_n = nt.nodes.new("ShaderNodeMath")
    flash_n.operation = "MULTIPLY"
    nt.links.new(z_mask.outputs["Result"], flash_n.inputs[0])
    nt.links.new(d_sharp.outputs["Result"], flash_n.inputs[1])

    flash_s = nt.nodes.new("ShaderNodeMath")
    flash_s.operation = "MULTIPLY"
    nt.links.new(flash_n.outputs["Value"], flash_s.inputs[0])
    nt.links.new(n_fire_amount.outputs[0], flash_s.inputs[1])

    pv.inputs["Emission Color"].default_value = (1.0, 0.58, 0.16, 1.0)
    nt.links.new(flash_s.outputs["Value"], pv.inputs["Emission Strength"])

    return mat


def simulate_fireball_parcels(seed=42):
    """Cohesive, dense, dramatic 3D mushroom fireball filling ~75% of the frame cleanly."""
    rng = random.Random(seed)
    parcels = []

    # 1) Massive fused central mushroom head (18 overlapping billowing puffs)
    for i in range(18):
        ang = (i / 18.0) * math.tau + rng.uniform(-0.18, 0.18)
        ring_r = rng.uniform(0.18, 0.85)
        parcels.append({
            "x0": math.cos(ang) * 0.15,
            "y0": math.sin(ang) * 0.15,
            "z0": rng.uniform(0.30, 0.65),
            "vx": math.cos(ang) * ring_r * 1.45,
            "vy": math.sin(ang) * ring_r * 1.45,
            "vz": rng.uniform(1.8, 3.2),
            "r0": rng.uniform(0.36, 0.52),
            "r1": rng.uniform(0.82, 1.18),
            "drag": rng.uniform(1.8, 2.4),
            "buoy": rng.uniform(0.45, 0.85),
        })

    # 2) Thick boiling stem & central fire core bridging base to crown (10 puffs)
    for i in range(10):
        ang = rng.uniform(0, math.tau)
        parcels.append({
            "x0": math.cos(ang) * rng.uniform(0.05, 0.28),
            "y0": math.sin(ang) * rng.uniform(0.05, 0.28),
            "z0": rng.uniform(0.22, 0.55),
            "vx": math.cos(ang) * rng.uniform(0.15, 0.65),
            "vy": math.sin(ang) * rng.uniform(0.15, 0.65),
            "vz": rng.uniform(0.7, 1.9),
            "r0": rng.uniform(0.38, 0.54),
            "r1": rng.uniform(0.74, 1.05),
            "drag": rng.uniform(2.0, 2.6),
            "buoy": rng.uniform(0.30, 0.55),
        })

    # 3) Sweeping ground-hugging base-surge collar fused into the stem (12 puffs)
    for i in range(12):
        ang = (i / 12.0) * math.tau + rng.uniform(-0.16, 0.16)
        spd = rng.uniform(1.35, 2.25)
        parcels.append({
            "x0": math.cos(ang) * 0.25,
            "y0": math.sin(ang) * 0.25,
            "z0": rng.uniform(0.22, 0.42),
            "vx": math.cos(ang) * spd,
            "vy": math.sin(ang) * spd,
            "vz": rng.uniform(0.15, 0.55),
            "r0": rng.uniform(0.30, 0.44),
            "r1": rng.uniform(0.68, 0.96),
            "drag": rng.uniform(2.2, 2.9),
            "buoy": rng.uniform(0.08, 0.22),
        })
    return parcels


def simulate_dirt_parcels(seed=108):
    """Cohesive, thick vertical military 40mm / Frag / RPG earth & dust geyser filling ~75% of the frame."""
    rng = random.Random(seed)
    parcels = []

    # 1) Dense towering central earth column (18 overlapping vertical puffs)
    for i in range(18):
        ang = rng.uniform(0, math.tau)
        spread = rng.uniform(0.10, 0.72)
        vz = rng.uniform(1.8, 4.8)
        parcels.append({
            "x0": math.cos(ang) * 0.12,
            "y0": math.sin(ang) * 0.12,
            "z0": rng.uniform(0.15, 0.45),
            "vx": math.cos(ang) * spread,
            "vy": math.sin(ang) * spread,
            "vz": vz,
            "r0": rng.uniform(0.28, 0.42),
            "r1": rng.uniform(0.64, 0.94),
            "drag": rng.uniform(1.65, 2.25),
            "buoy": rng.uniform(-0.35, 0.22),
        })

    # 2) Dramatic V-shaped explosive ejecta shoulders fanning out from the blast pit (10 puffs)
    for i in range(10):
        ang = (i / 10.0) * math.tau + rng.uniform(-0.20, 0.20)
        elev = rng.uniform(0.60, 1.05)
        spd = rng.uniform(2.0, 3.4)
        parcels.append({
            "x0": math.cos(ang) * 0.18,
            "y0": math.sin(ang) * 0.18,
            "z0": 0.25,
            "vx": math.cos(ang) * math.cos(elev) * spd,
            "vy": math.sin(ang) * math.cos(elev) * spd,
            "vz": math.sin(elev) * spd,
            "r0": rng.uniform(0.24, 0.36),
            "r1": rng.uniform(0.54, 0.80),
            "drag": rng.uniform(2.0, 2.6),
            "buoy": rng.uniform(-0.55, -0.10),
        })

    # 3) Thick rolling ground dust collar (14 puffs)
    for i in range(14):
        ang = (i / 14.0) * math.tau + rng.uniform(-0.15, 0.15)
        spd = rng.uniform(1.5, 2.5)
        parcels.append({
            "x0": math.cos(ang) * 0.24,
            "y0": math.sin(ang) * 0.24,
            "z0": rng.uniform(0.18, 0.36),
            "vx": math.cos(ang) * spd,
            "vy": math.sin(ang) * spd,
            "vz": rng.uniform(0.18, 0.55),
            "r0": rng.uniform(0.28, 0.40),
            "r1": rng.uniform(0.66, 0.92),
            "drag": rng.uniform(2.2, 2.9),
            "buoy": rng.uniform(0.05, 0.18),
        })
    return parcels


def eval_parcel(p, t_sec):
    k = p["drag"]
    m = (1.0 - math.exp(-k * t_sec)) / k
    x = p["x0"] + p["vx"] * m
    y = p["y0"] + p["vy"] * m
    z = p["z0"] + p["vz"] * m + 0.5 * p["buoy"] * t_sec * t_sec
    z = max(0.18, z)
    grow = math.sqrt(min(1.0, t_sec / 1.45))
    r = p["r0"] + (p["r1"] - p["r0"]) * grow
    return x, y, z, r


def render_flipbook(kind, frames_to_render, res_px, out_atlas_path, preview_only=False):
    t_start = time.time()
    scene = clear_scene()
    if kind == "fireball":
        # Tight framing filling ~80% of the tile so every cauliflower curl is razor sharp at 384x384!
        setup_lighting_and_camera(scene, res_px, cam_dist=11.0, cam_z=4.0, look_z=1.35, ortho_scale=4.20)
        mat = build_fireball_material()
        parcels = simulate_fireball_parcels(seed=42)
        total_sim_sec = 1.95
    else:
        setup_lighting_and_camera(scene, res_px, cam_dist=11.0, cam_z=4.0, look_z=1.42, ortho_scale=4.35)
        mat = build_dirt_plume_material()
        parcels = simulate_dirt_parcels(seed=108)
        total_sim_sec = 1.85

    mb_data = bpy.data.metaballs.new("BlastMB")
    mb_data.resolution = 0.14
    mb_data.render_resolution = 0.12
    mb_data.threshold = 0.48
    mb_obj = bpy.data.objects.new("BlastMB", mb_data)
    scene.collection.objects.link(mb_obj)
    mb_obj.hide_render = True

    elems = [mb_data.elements.new(type="BALL") for _ in parcels]

    mesh_data = bpy.data.meshes.new("BlastShellMesh")
    mesh_obj = bpy.data.objects.new("BlastShell", mesh_data)
    scene.collection.objects.link(mesh_obj)
    mesh_obj.hide_render = True

    bpy.ops.object.volume_add(location=(0.0, 0.0, 0.0))
    vol_obj = bpy.context.active_object
    vol_obj.name = "BlastVolume"
    vol_obj.data.materials.append(mat)

    m2v = vol_obj.modifiers.new("M2V", "MESH_TO_VOLUME")
    m2v.object = mesh_obj
    m2v.resolution_mode = "VOXEL_AMOUNT"
    m2v.voxel_amount = 112
    m2v.interior_band_width = 0.40
    m2v.density = 1.4

    tex_big = bpy.data.textures.new("BillowBig", type="CLOUDS")
    tex_big.noise_basis = "VORONOI_F1"
    tex_big.noise_scale = 0.65
    tex_big.noise_depth = 3
    disp_big = vol_obj.modifiers.new("DispBig", "VOLUME_DISPLACE")
    disp_big.texture = tex_big
    disp_big.texture_map_mode = "OBJECT"
    disp_big.strength = 0.46
    disp_big.texture_mid_level = (0.48, 0.48, 0.48)

    tex_fine = bpy.data.textures.new("BillowFine", type="CLOUDS")
    tex_fine.noise_basis = "IMPROVED_PERLIN"
    tex_fine.noise_scale = 0.28
    tex_fine.noise_depth = 4
    disp_fine = vol_obj.modifiers.new("DispFine", "VOLUME_DISPLACE")
    disp_fine.texture = tex_fine
    disp_fine.texture_map_mode = "OBJECT"
    disp_fine.strength = 0.24
    disp_fine.texture_mid_level = (0.50, 0.50, 0.50)

    bpy.ops.object.empty_add(type="PLAIN_AXES", location=(0, 0, 0))
    disp_empty = bpy.context.active_object
    disp_big.texture_map_object = disp_empty
    disp_fine.texture_map_object = disp_empty

    nt = mat.node_tree
    tmp_dir = PREVIEW_DIR / f"tmp_{kind}"
    tmp_dir.mkdir(parents=True, exist_ok=True)
    rendered_images = {}

    for fi in frames_to_render:
        u = fi / 35.0
        t_sec = 0.04 + u * total_sim_sec
        frame_path = tmp_dir / f"f{fi:02d}.png"
        need_render = True
        if not preview_only and frame_path.is_file() and frame_path.stat().st_size > 2000:
            im_check = Image.open(frame_path)
            if im_check.size == (res_px, res_px):
                need_render = False
        if need_render:
            # Rapid explosive bloom on frames 0..4, then steady buoyant rise
            bloom = 0.52 + 0.54 * min(1.0, (fi + 1) / 4.5)
            for p, e in zip(parcels, elems):
                x, y, z, r = eval_parcel(p, t_sec)
                e.co = (x, y, z)
                e.radius = r * bloom

            disp_empty.location = (0.0, 0.0, -u * 1.45)
            disp_big.strength = 0.26 + 0.38 * math.sqrt(u)
            disp_fine.strength = 0.16 + 0.22 * u

            deps = bpy.context.evaluated_depsgraph_get()
            mb_eval = mb_obj.evaluated_get(deps)
            new_mesh = bpy.data.meshes.new_from_object(mb_eval)
            old_mesh = mesh_obj.data
            mesh_obj.data = new_mesh
            bpy.data.meshes.remove(old_mesh)

            nt.nodes["NoiseShiftZ"].outputs[0].default_value = u * 1.85
            nt.nodes["NoiseTimeW"].outputs[0].default_value = u * 1.35

            if kind == "fireball":
                if u < 0.14:
                    dens = 34.0
                elif u < 0.70:
                    dens = 34.0 - (u - 0.14) * 14.0
                else:
                    fade_t = min(1.0, max(0.0, (u - 0.70) / 0.30))
                    dens = max(0.08, 26.0 * (max(0.0, 1.0 - fade_t) ** 1.85))
                nt.nodes["DensityScale"].outputs[0].default_value = dens

                if u < 0.10:
                    fire_amt = 60.0 - u * 120.0
                    fire_temp = 4200.0 - u * 2400.0
                    fire_th = 0.21 + u * 0.60
                elif u < 0.50:
                    k = min(1.0, max(0.0, (u - 0.10) / 0.40))
                    fire_amt = 48.0 * (max(0.0, 1.0 - k) ** 1.35) + 7.5 * max(0.0, 1.0 - k)
                    fire_temp = 3960.0 - k * 1650.0
                    fire_th = 0.27 + k * 0.20
                elif u < 0.76:
                    k = min(1.0, max(0.0, (u - 0.50) / 0.26))
                    fire_amt = 7.5 * (max(0.0, 1.0 - k) ** 1.75)
                    fire_temp = 2310.0 - k * 750.0
                    fire_th = 0.47 + k * 0.16
                else:
                    fire_amt = 0.0
                    fire_temp = 1500.0
                    fire_th = 0.68

                nt.nodes["FireAmount"].outputs[0].default_value = fire_amt
                nt.nodes["FireTemp"].outputs[0].default_value = fire_temp
                nt.nodes["FireThresh"].outputs[0].default_value = fire_th
            else:
                if u < 0.16:
                    dens = 30.0
                elif u < 0.68:
                    dens = 30.0 - (u - 0.16) * 13.0
                else:
                    fade_t = min(1.0, max(0.0, (u - 0.68) / 0.32))
                    dens = max(0.08, 23.0 * (max(0.0, 1.0 - fade_t) ** 1.8))
                nt.nodes["DensityScale"].outputs[0].default_value = dens

                if u < 0.15:
                    flash = 20.0 * (max(0.0, 1.0 - u / 0.15) ** 1.55)
                else:
                    flash = 0.0
                nt.nodes["FireAmount"].outputs[0].default_value = flash

            scene.render.filepath = str(frame_path)
            bpy.ops.render.render(write_still=True)

        img = Image.open(frame_path).convert("RGBA")
        arr = np.array(img, dtype=np.float32) / 255.0

        # Safety soft margin feather ONLY in outer 5% edge so zero straight tile borders ever show in UE
        h, w = arr.shape[:2]
        yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
        nx = np.abs((xx / (w - 1)) * 2.0 - 1.0)
        ny = np.abs((yy / (h - 1)) * 2.0 - 1.0)
        edge = np.maximum(nx, ny)
        margin_mask = np.clip((1.0 - edge) / 0.055, 0.0, 1.0)
        margin_mask = margin_mask * margin_mask * (3.0 - 2.0 * margin_mask)
        arr[:, :, 3] *= margin_mask

        if fi >= 32:
            tail = max(0.0, 1.0 - (fi - 31) / 4.2)
            arr[:, :, 3] *= tail

        rendered_images[fi] = Image.fromarray((np.clip(arr, 0.0, 1.0) * 255.0).astype(np.uint8), "RGBA")
        print(f"[{kind}] frame {fi:02d}/35 done ({time.time() - t_start:.1f}s elapsed)", flush=True)

    if preview_only:
        n = len(frames_to_render)
        sheet = Image.new("RGB", (res_px * n, res_px), (62, 76, 88))
        for idx, fi in enumerate(frames_to_render):
            tile = rendered_images[fi]
            bg = Image.new("RGB", (res_px, res_px), (84, 96, 86))  # Match daylight grassy terrain backdrop!
            bg.paste(tile, (0, 0), tile)
            sheet.paste(bg, (idx * res_px, 0))
        PREVIEW_DIR.mkdir(parents=True, exist_ok=True)
        out_prev = PREVIEW_DIR / f"preview_{kind}.png"
        sheet.save(out_prev)
        print(f"SAVED PREVIEW {out_prev} ({time.time() - t_start:.1f}s)", flush=True)
    else:
        atlas = Image.new("RGBA", (res_px * 6, res_px * 6), (0, 0, 0, 0))
        for fi in range(36):
            r = fi // 6
            c = fi % 6
            atlas.paste(rendered_images[fi], (c * res_px, r * res_px))
        out_atlas_path.parent.mkdir(parents=True, exist_ok=True)
        atlas.save(out_atlas_path)
        bg = Image.new("RGB", atlas.size, (84, 96, 86))
        bg.paste(atlas, (0, 0), atlas)
        contact = bg.resize((1200, 1200), Image.Resampling.LANCZOS)
        PREVIEW_DIR.mkdir(parents=True, exist_ok=True)
        contact.save(PREVIEW_DIR / f"contact_{kind}_6x6.png")
        print(f"SAVED ATLAS {out_atlas_path} ({out_atlas_path.stat().st_size / (1024*1024):.2f} MB) in {time.time() - t_start:.1f}s", flush=True)


def make_value_noise_2d(size, freq, seed):
    rng = np.random.default_rng(seed)
    g = rng.random((freq + 1, freq + 1), dtype=np.float32)
    g[-1, :] = g[0, :]
    g[:, -1] = g[:, 0]
    coords = np.linspace(0.0, freq, size, endpoint=False, dtype=np.float32)
    xi = np.floor(coords).astype(np.int32)
    xf = coords - xi
    u = xf * xf * (3.0 - 2.0 * xf)
    x0 = xi % freq
    x1 = (x0 + 1) % freq
    c00 = g[x0[:, None], x0[None, :]]
    c10 = g[x1[:, None], x0[None, :]]
    c01 = g[x0[:, None], x1[None, :]]
    c11 = g[x1[:, None], x1[None, :]]
    a = c00 * (1.0 - u[:, None]) + c10 * u[:, None]
    b = c01 * (1.0 - u[:, None]) + c11 * u[:, None]
    return a * (1.0 - u[None, :]) + b * u[None, :]


def fbm_2d(size, octaves, base_freq, seed):
    acc = np.zeros((size, size), dtype=np.float32)
    amp = 0.5
    norm = 0.0
    for k in range(octaves):
        acc += amp * make_value_noise_2d(size, base_freq * (2 ** k), seed + k * 37)
        norm += amp
        amp *= 0.52
    return acc / norm


def generate_shockwave_and_crater():
    """Generate turbulent supersonic ground shockwave ring + organic charred blast crater decal."""
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    N = 1024
    yy, xx = np.mgrid[0:N, 0:N].astype(np.float32)
    ux = (xx / (N - 1)) * 2.0 - 1.0
    uy = (yy / (N - 1)) * 2.0 - 1.0
    r = np.sqrt(ux * ux + uy * uy)
    ang = np.arctan2(uy, ux)

    # 1) T_Explosion_ShockRing.png: turbulent broken dust wavefront + crisp condensation shock rim
    n1 = fbm_2d(N, 6, 5, 701)
    n2 = fbm_2d(N, 5, 16, 709)
    n3 = fbm_2d(N, 4, 32, 719)
    r_warp = r + (n1 - 0.5) * 0.10 + (n2 - 0.5) * 0.045
    outer_ring = np.exp(-((r_warp - 0.80) / 0.045) ** 2) * (0.65 + 0.35 * n2)
    dust_skirt = np.exp(-((r_warp - 0.68) / 0.14) ** 2) * np.clip((n1 * 0.7 + n3 * 0.5 - 0.18) * 1.6, 0.0, 1.0)
    edge_cut = np.clip((0.97 - r) / 0.06, 0.0, 1.0)
    alpha = np.clip((outer_ring * 0.88 + dust_skirt * 0.62) * edge_cut, 0.0, 1.0)
    rim_mix = np.clip(outer_ring * 1.25, 0.0, 1.0)
    col_r = 0.52 * (1.0 - rim_mix) + 0.96 * rim_mix
    col_g = 0.44 * (1.0 - rim_mix) + 0.92 * rim_mix
    col_b = 0.34 * (1.0 - rim_mix) + 0.84 * rim_mix
    shock = np.stack([col_r, col_g, col_b, alpha], axis=-1)
    Image.fromarray((np.clip(shock, 0.0, 1.0) * 255.0).astype(np.uint8), "RGBA").save(OUT_DIR / "T_Explosion_ShockRing.png")

    # 2) T_Explosion_Crater.png: organic jagged charred blast pit + uneven scorched topsoil ring (not symmetric!)
    c1 = fbm_2d(N, 6, 4, 911)
    c2 = fbm_2d(N, 5, 12, 929)
    c3 = fbm_2d(N, 4, 28, 947)
    rays = np.clip(0.5 + 0.5 * np.sin(ang * 7.0 + c1 * 5.2) * np.cos(ang * 13.0 - c2 * 4.0), 0.0, 1.0)
    r_scorch = r + (c1 - 0.5) * 0.20 + (c2 - 0.5) * 0.08 - rays * 0.11 * np.clip(r * 1.4, 0.0, 1.0)
    pit_core = np.clip(1.0 - r_scorch / 0.44, 0.0, 1.0) ** 1.15
    torn_earth = np.exp(-((r_scorch - 0.48) / 0.14) ** 2) * (0.45 + 0.55 * c2)
    outer_soot = np.clip(1.0 - r_scorch / 0.84, 0.0, 1.0) ** 1.85 * (0.40 + 0.60 * c3)
    edge_fade = np.clip((0.95 - r) / 0.14, 0.0, 1.0)
    c_alpha = np.clip((pit_core * 0.96 + torn_earth * 0.62 + outer_soot * 0.52) * edge_fade, 0.0, 1.0)
    cr = 0.025 + 0.22 * torn_earth + 0.08 * outer_soot * c1
    cg = 0.023 + 0.16 * torn_earth + 0.068 * outer_soot * c1
    cb = 0.020 + 0.10 * torn_earth + 0.055 * outer_soot * c1
    crater = np.stack([cr, cg, cb, c_alpha], axis=-1)
    Image.fromarray((np.clip(crater, 0.0, 1.0) * 255.0).astype(np.uint8), "RGBA").save(OUT_DIR / "T_Explosion_Crater.png")
    print("SAVED T_Explosion_ShockRing.png and T_Explosion_Crater.png", flush=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--preview", action="store_true", help="Render 4 key frames of each flipbook at 384px")
    parser.add_argument("--only", choices=["all", "fireball", "dirt", "extras"], default="all")
    args = parser.parse_args()

    if args.preview:
        render_flipbook("fireball", [1, 6, 14, 24], 384, OUT_DIR / "T_Explosion_Fireball_6x6.png", preview_only=True)
        render_flipbook("dirt", [1, 6, 14, 24], 384, OUT_DIR / "T_Explosion_DirtPlume_6x6.png", preview_only=True)
        generate_shockwave_and_crater()
        return

    if args.only in ("all", "extras"):
        generate_shockwave_and_crater()
    if args.only in ("all", "fireball"):
        render_flipbook("fireball", list(range(36)), 384, OUT_DIR / "T_Explosion_Fireball_6x6.png", preview_only=False)
    if args.only in ("all", "dirt"):
        render_flipbook("dirt", list(range(36)), 384, OUT_DIR / "T_Explosion_DirtPlume_6x6.png", preview_only=False)


if __name__ == "__main__":
    main()
