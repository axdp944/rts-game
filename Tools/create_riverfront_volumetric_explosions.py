"""Generate AAA High-Contrast Sculpted Translucent 3D Cycles Volumetric Explosion Flipbooks (Round 2).

Addresses every visual critique from Judge Agent Round 1 (matching Refs 04-08):
1. High-contrast sculpted sunlit mid-grey / charcoal cauliflower outer billows wrapping around
   *localized* deep saturated fiery orange-amber internal pockets & glowing crevices (ZERO uniform
   pastel peach/cream blowout!).
2. Full 36-frame smooth evolution with ZERO blank final frames:
     f00-04: blazing volumetric golden-orange core flash
     f05-16: crisp sculpted sunlit grey/charcoal cauliflower framing deep orange-amber fire (Refs 04-06, 08p2)
     f17-26: towering sunlit grey/charcoal billows with smoldering deep-amber lower crevices (Refs 05, 08p3)
     f27-35: airy translucent sunlit grey wispy smoke dissipating cleanly through frame 35
3. Continuously rolling, expanding, shredding 36-frame DirtPlume (eliminates static shark-fin peak).
4. Organic turbulent billowing misty ground dust skirt (replaces thin geometric white shockwave ring).
"""

import argparse
import math
import random
import shutil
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
    scene.cycles.samples = 12
    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = 0.045
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = 3
    scene.cycles.diffuse_bounces = 1
    scene.cycles.glossy_bounces = 0
    scene.cycles.transmission_bounces = 0
    scene.cycles.volume_bounces = 1
    scene.cycles.transparent_max_bounces = 3
    scene.cycles.volume_step_rate = 0.78
    scene.cycles.volume_max_steps = 104
    scene.render.film_transparent = True
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.image_settings.color_depth = "8"
    try:
        scene.view_settings.view_transform = "Filmic"
        scene.view_settings.look = "High Contrast"
    except Exception:
        scene.view_settings.view_transform = "Standard"
        scene.view_settings.look = "None"
    scene.view_settings.exposure = 0.0
    return scene


def setup_lighting_and_camera(scene, res_px, cam_dist, cam_z, look_z, ortho_scale):
    # Strong crisp overhead-angled daylight Sun for sculpted sunlit top lobes (#65686E) & dark crevices (#1E2024)
    bpy.ops.object.light_add(type="SUN", location=(7.0, -6.0, 11.0))
    sun = bpy.context.active_object
    sun.data.energy = 12.0
    sun.data.color = (1.0, 0.96, 0.90)
    sun.data.angle = math.radians(1.8)
    sun.rotation_euler = (math.radians(38.0), math.radians(18.0), math.radians(-42.0))

    # Cool blue-grey sky fill so shaded undersides stay rich charcoal-grey (NEVER dead #000000!)
    bpy.ops.object.light_add(type="SUN", location=(-6.0, 5.0, 4.0))
    fill = bpy.context.active_object
    fill.data.energy = 2.6
    fill.data.color = (0.70, 0.80, 0.98)
    fill.rotation_euler = (math.radians(68.0), math.radians(-18.0), math.radians(135.0))

    world = bpy.data.worlds.new("ExpWorld")
    scene.world = world
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.28, 0.32, 0.38, 1.0)
        bg.inputs["Strength"].default_value = 0.50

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
    """High-contrast sculpted grey/charcoal cauliflower billows framing localized deep-orange fire pockets."""
    mat = bpy.data.materials.new("M_VolFireball")
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    pv = nt.nodes.new("ShaderNodeVolumePrincipled")
    nt.links.new(pv.outputs["Volume"], out.inputs["Volume"])

    n_density_scale = nt.nodes.new("ShaderNodeValue")
    n_density_scale.name = "DensityScale"
    n_density_scale.outputs[0].default_value = 18.0

    n_fire_amount = nt.nodes.new("ShaderNodeValue")
    n_fire_amount.name = "FireAmount"
    n_fire_amount.outputs[0].default_value = 10.0

    n_sss_amount = nt.nodes.new("ShaderNodeValue")
    n_sss_amount.name = "SubsurfaceGlow"
    n_sss_amount.outputs[0].default_value = 2.0

    n_fire_radius = nt.nodes.new("ShaderNodeValue")
    n_fire_radius.name = "FireRadius"
    n_fire_radius.outputs[0].default_value = 1.05

    n_fire_thresh = nt.nodes.new("ShaderNodeValue")
    n_fire_thresh.name = "FireThresh"
    n_fire_thresh.outputs[0].default_value = 0.24

    n_core_z = nt.nodes.new("ShaderNodeValue")
    n_core_z.name = "CoreZ"
    n_core_z.outputs[0].default_value = 0.72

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

    # Turbulent swirling warp
    noise_warp = nt.nodes.new("ShaderNodeTexNoise")
    noise_warp.noise_dimensions = "4D"
    noise_warp.inputs["Scale"].default_value = 1.55
    noise_warp.inputs["Detail"].default_value = 5.0
    noise_warp.inputs["Roughness"].default_value = 0.64
    nt.links.new(pos_shift.outputs["Vector"], noise_warp.inputs["Vector"])
    nt.links.new(n_noise_w.outputs[0], noise_warp.inputs["W"])

    warp_scale = nt.nodes.new("ShaderNodeVectorMath")
    warp_scale.operation = "SCALE"
    warp_scale.inputs["Scale"].default_value = 0.52
    nt.links.new(noise_warp.outputs["Color"], warp_scale.inputs[0])

    warped_pos = nt.nodes.new("ShaderNodeVectorMath")
    warped_pos.operation = "ADD"
    nt.links.new(pos_shift.outputs["Vector"], warped_pos.inputs[0])
    nt.links.new(warp_scale.outputs["Vector"], warped_pos.inputs[1])

    # Crisp multi-scale cauliflower florets: medium bulbous domes + fine tight sub-knuckles + wispy FBM
    vor_med = nt.nodes.new("ShaderNodeTexVoronoi")
    vor_med.voronoi_dimensions = "4D"
    vor_med.feature = "F1"
    vor_med.inputs["Scale"].default_value = 3.10
    nt.links.new(warped_pos.outputs["Vector"], vor_med.inputs["Vector"])
    nt.links.new(n_noise_w.outputs[0], vor_med.inputs["W"])

    vor_med_inv = nt.nodes.new("ShaderNodeMath")
    vor_med_inv.operation = "SUBTRACT"
    vor_med_inv.inputs[0].default_value = 1.0
    nt.links.new(vor_med.outputs["Distance"], vor_med_inv.inputs[1])

    vor_fine = nt.nodes.new("ShaderNodeTexVoronoi")
    vor_fine.voronoi_dimensions = "4D"
    vor_fine.feature = "F1"
    vor_fine.inputs["Scale"].default_value = 7.40
    nt.links.new(warped_pos.outputs["Vector"], vor_fine.inputs["Vector"])
    nt.links.new(n_noise_w.outputs[0], vor_fine.inputs["W"])

    vor_fine_inv = nt.nodes.new("ShaderNodeMath")
    vor_fine_inv.operation = "SUBTRACT"
    vor_fine_inv.inputs[0].default_value = 1.0
    nt.links.new(vor_fine.outputs["Distance"], vor_fine_inv.inputs[1])

    noise_fbm = nt.nodes.new("ShaderNodeTexNoise")
    noise_fbm.noise_dimensions = "4D"
    noise_fbm.inputs["Scale"].default_value = 3.80
    noise_fbm.inputs["Detail"].default_value = 6.0
    noise_fbm.inputs["Roughness"].default_value = 0.70
    nt.links.new(warped_pos.outputs["Vector"], noise_fbm.inputs["Vector"])
    nt.links.new(n_noise_w.outputs[0], noise_fbm.inputs["W"])

    mix_v = nt.nodes.new("ShaderNodeMix")
    mix_v.data_type = "FLOAT"
    mix_v.inputs["Factor"].default_value = 0.42
    nt.links.new(vor_med_inv.outputs["Value"], mix_v.inputs["A"])
    nt.links.new(vor_fine_inv.outputs["Value"], mix_v.inputs["B"])

    mix_shape = nt.nodes.new("ShaderNodeMix")
    mix_shape.data_type = "FLOAT"
    mix_shape.inputs["Factor"].default_value = 0.28
    nt.links.new(mix_v.outputs["Result"], mix_shape.inputs["A"])
    nt.links.new(noise_fbm.outputs["Fac"], mix_shape.inputs["B"])

    d_base = nt.nodes.new("ShaderNodeMath")
    d_base.operation = "MULTIPLY"
    nt.links.new(attr_d.outputs["Fac"], d_base.inputs[0])
    nt.links.new(mix_shape.outputs["Result"], d_base.inputs[1])

    # Dual-regime density: crisp sculpted cauliflower knuckles + wispy translucent outer haze
    d_crisp = nt.nodes.new("ShaderNodeMapRange")
    d_crisp.interpolation_type = "SMOOTHSTEP"
    d_crisp.inputs["From Min"].default_value = 0.24
    d_crisp.inputs["From Max"].default_value = 0.44
    d_crisp.inputs["To Min"].default_value = 0.0
    d_crisp.inputs["To Max"].default_value = 1.0
    nt.links.new(d_base.outputs["Value"], d_crisp.inputs["Value"])

    d_veil = nt.nodes.new("ShaderNodeMapRange")
    d_veil.interpolation_type = "SMOOTHSTEP"
    d_veil.inputs["From Min"].default_value = 0.05
    d_veil.inputs["From Max"].default_value = 0.42
    d_veil.inputs["To Min"].default_value = 0.0
    d_veil.inputs["To Max"].default_value = 0.14
    nt.links.new(d_base.outputs["Value"], d_veil.inputs["Value"])

    d_comb = nt.nodes.new("ShaderNodeMath")
    d_comb.operation = "ADD"
    nt.links.new(d_crisp.outputs["Result"], d_comb.inputs[0])
    nt.links.new(d_veil.outputs["Result"], d_comb.inputs[1])

    d_final = nt.nodes.new("ShaderNodeMath")
    d_final.operation = "MULTIPLY"
    nt.links.new(d_comb.outputs["Value"], d_final.inputs[0])
    nt.links.new(n_density_scale.outputs[0], d_final.inputs[1])
    nt.links.new(d_final.outputs["Value"], pv.inputs["Density"])

    # Sculpted sunlit grey / charcoal smoke albedo (Judge target: sunlit crests #65686E, mid #3E4147, deep #1E2024!)
    smoke_ramp = nt.nodes.new("ShaderNodeValToRGB")
    smoke_ramp.color_ramp.elements[0].position = 0.18
    smoke_ramp.color_ramp.elements[0].color = (0.09, 0.095, 0.105, 1.0)
    e_mid = smoke_ramp.color_ramp.elements.new(0.54)
    e_mid.color = (0.26, 0.27, 0.29, 1.0)
    smoke_ramp.color_ramp.elements[2].position = 0.86
    smoke_ramp.color_ramp.elements[2].color = (0.58, 0.60, 0.63, 1.0)
    nt.links.new(mix_shape.outputs["Result"], smoke_ramp.inputs["Fac"])
    nt.links.new(smoke_ramp.outputs["Color"], pv.inputs["Color"])
    pv.inputs["Anisotropy"].default_value = 0.34

    # LOCALIZED INTERNAL FIRE POCKETS & CREVICE SUBSURFACE GLOW!
    # Confined cleanly inside FireRadius AND carved sharply by turbulent noise + Voronoi crevices
    # so outer sunlit grey/charcoal cauliflower billows dramatically frame & occlude the fire (Refs 04-06, 08)!
    core_vec = nt.nodes.new("ShaderNodeCombineXYZ")
    nt.links.new(n_core_z.outputs[0], core_vec.inputs["Z"])

    dist_node = nt.nodes.new("ShaderNodeVectorMath")
    dist_node.operation = "DISTANCE"
    nt.links.new(texcoord.outputs["Object"], dist_node.inputs[0])
    nt.links.new(core_vec.outputs["Vector"], dist_node.inputs[1])

    dist_norm = nt.nodes.new("ShaderNodeMath")
    dist_norm.operation = "DIVIDE"
    nt.links.new(dist_node.outputs["Value"], dist_norm.inputs[0])
    nt.links.new(n_fire_radius.outputs[0], dist_norm.inputs[1])

    radial_falloff = nt.nodes.new("ShaderNodeMapRange")
    radial_falloff.interpolation_type = "SMOOTHSTEP"
    radial_falloff.inputs["From Min"].default_value = 0.12
    radial_falloff.inputs["From Max"].default_value = 1.05
    radial_falloff.inputs["To Min"].default_value = 1.0
    radial_falloff.inputs["To Max"].default_value = 0.0
    nt.links.new(dist_norm.outputs["Value"], radial_falloff.inputs["Value"])

    # High-contrast turbulent fire islands so dark/grey smoke curls slash boldly across the fire!
    fire_noise = nt.nodes.new("ShaderNodeTexNoise")
    fire_noise.noise_dimensions = "4D"
    fire_noise.inputs["Scale"].default_value = 2.25
    fire_noise.inputs["Detail"].default_value = 6.0
    fire_noise.inputs["Roughness"].default_value = 0.66
    nt.links.new(warped_pos.outputs["Vector"], fire_noise.inputs["Vector"])
    nt.links.new(n_noise_w.outputs[0], fire_noise.inputs["W"])

    # Sharp crevice mask: fire burns brightly ONLY in deep Voronoi valleys (high Distance),
    # while convex outer puff domes (low Distance) stay sculpted cool grey/charcoal smoke!
    crevice_mask = nt.nodes.new("ShaderNodeMapRange")
    crevice_mask.interpolation_type = "SMOOTHSTEP"
    crevice_mask.inputs["From Min"].default_value = 0.28
    crevice_mask.inputs["From Max"].default_value = 0.72
    crevice_mask.inputs["To Min"].default_value = 0.0
    crevice_mask.inputs["To Max"].default_value = 1.0
    nt.links.new(vor_med.outputs["Distance"], crevice_mask.inputs["Value"])

    # Combine radial core * fire_noise * (0.28 + 0.72 * crevice_mask)
    crev_bias = nt.nodes.new("ShaderNodeMapRange")
    crev_bias.inputs["From Min"].default_value = 0.0
    crev_bias.inputs["From Max"].default_value = 1.0
    crev_bias.inputs["To Min"].default_value = 0.22
    crev_bias.inputs["To Max"].default_value = 1.25
    nt.links.new(crevice_mask.outputs["Result"], crev_bias.inputs["Value"])

    hn1 = nt.nodes.new("ShaderNodeMath")
    hn1.operation = "MULTIPLY"
    nt.links.new(fire_noise.outputs["Fac"], hn1.inputs[0])
    nt.links.new(crev_bias.outputs["Result"], hn1.inputs[1])

    hn2 = nt.nodes.new("ShaderNodeMath")
    hn2.operation = "MULTIPLY"
    nt.links.new(radial_falloff.outputs["Result"], hn2.inputs[0])
    nt.links.new(hn1.outputs["Value"], hn2.inputs[1])

    # Subtract animated FireThresh so fire shrinks cleanly into recessed glowing pockets as cloud cools!
    heat_sub = nt.nodes.new("ShaderNodeMath")
    heat_sub.operation = "SUBTRACT"
    nt.links.new(hn2.outputs["Value"], heat_sub.inputs[0])
    nt.links.new(n_fire_thresh.outputs[0], heat_sub.inputs[1])

    heat_norm = nt.nodes.new("ShaderNodeMapRange")
    heat_norm.inputs["From Min"].default_value = 0.0
    heat_norm.inputs["From Max"].default_value = 0.42
    heat_norm.inputs["To Min"].default_value = 0.0
    heat_norm.inputs["To Max"].default_value = 1.0
    nt.links.new(heat_sub.outputs["Value"], heat_norm.inputs["Value"])

    pres_mask = nt.nodes.new("ShaderNodeMapRange")
    pres_mask.inputs["From Min"].default_value = 0.05
    pres_mask.inputs["From Max"].default_value = 0.35
    pres_mask.inputs["To Min"].default_value = 0.0
    pres_mask.inputs["To Max"].default_value = 1.0
    nt.links.new(d_comb.outputs["Value"], pres_mask.inputs["Value"])

    heat_vol = nt.nodes.new("ShaderNodeMath")
    heat_vol.operation = "MULTIPLY"
    nt.links.new(heat_norm.outputs["Result"], heat_vol.inputs[0])
    nt.links.new(pres_mask.outputs["Result"], heat_vol.inputs[1])

    # Steep power curve for blazing core + moderate localized subsurface ember glow
    core_pow = nt.nodes.new("ShaderNodeMath")
    core_pow.operation = "POWER"
    core_pow.inputs[1].default_value = 2.0
    nt.links.new(heat_vol.outputs["Value"], core_pow.inputs[0])

    core_str = nt.nodes.new("ShaderNodeMath")
    core_str.operation = "MULTIPLY"
    nt.links.new(core_pow.outputs["Value"], core_str.inputs[0])
    nt.links.new(n_fire_amount.outputs[0], core_str.inputs[1])

    sss_str = nt.nodes.new("ShaderNodeMath")
    sss_str.operation = "MULTIPLY"
    nt.links.new(heat_vol.outputs["Value"], sss_str.inputs[0])
    nt.links.new(n_sss_amount.outputs[0], sss_str.inputs[1])

    total_em = nt.nodes.new("ShaderNodeMath")
    total_em.operation = "ADD"
    nt.links.new(core_str.outputs["Value"], total_em.inputs[0])
    nt.links.new(sss_str.outputs["Value"], total_em.inputs[1])

    # Deep saturated incandescent crimson -> blazing fiery orange -> rich golden core (NEVER pastel peach!)
    fire_ramp = nt.nodes.new("ShaderNodeValToRGB")
    fire_ramp.color_ramp.elements[0].position = 0.05
    fire_ramp.color_ramp.elements[0].color = (0.58, 0.025, 0.001, 1.0)
    f1 = fire_ramp.color_ramp.elements.new(0.35)
    f1.color = (1.00, 0.14, 0.004, 1.0)
    f2 = fire_ramp.color_ramp.elements.new(0.72)
    f2.color = (1.00, 0.38, 0.020, 1.0)
    fire_ramp.color_ramp.elements[3].position = 0.95
    fire_ramp.color_ramp.elements[3].color = (1.00, 0.82, 0.28, 1.0)
    nt.links.new(heat_vol.outputs["Value"], fire_ramp.inputs["Fac"])

    nt.links.new(fire_ramp.outputs["Color"], pv.inputs["Emission Color"])
    nt.links.new(total_em.outputs["Value"], pv.inputs["Emission Strength"])

    return mat


def build_dirt_plume_material():
    """Crisp, continuously billowing & shredding sunlit earth/dust smoke geyser (ZERO static blob!)."""
    mat = bpy.data.materials.new("M_VolDirtPlume")
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    pv = nt.nodes.new("ShaderNodeVolumePrincipled")
    nt.links.new(pv.outputs["Volume"], out.inputs["Volume"])

    n_density_scale = nt.nodes.new("ShaderNodeValue")
    n_density_scale.name = "DensityScale"
    n_density_scale.outputs[0].default_value = 15.0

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

    # Domain warp so dust column curls and breaks apart organically over all 36 frames!
    noise_warp = nt.nodes.new("ShaderNodeTexNoise")
    noise_warp.noise_dimensions = "4D"
    noise_warp.inputs["Scale"].default_value = 1.60
    noise_warp.inputs["Detail"].default_value = 4.0
    noise_warp.inputs["Roughness"].default_value = 0.62
    nt.links.new(pos_shift.outputs["Vector"], noise_warp.inputs["Vector"])
    nt.links.new(n_noise_w.outputs[0], noise_warp.inputs["W"])

    warp_s = nt.nodes.new("ShaderNodeVectorMath")
    warp_s.operation = "SCALE"
    warp_s.inputs["Scale"].default_value = 0.55
    nt.links.new(noise_warp.outputs["Color"], warp_s.inputs[0])

    warped = nt.nodes.new("ShaderNodeVectorMath")
    warped.operation = "ADD"
    nt.links.new(pos_shift.outputs["Vector"], warped.inputs[0])
    nt.links.new(warp_s.outputs["Vector"], warped.inputs[1])

    stretch = nt.nodes.new("ShaderNodeVectorMath")
    stretch.operation = "MULTIPLY"
    stretch.inputs[1].default_value = (1.35, 1.35, 0.85)
    nt.links.new(warped.outputs["Vector"], stretch.inputs[0])

    vor_m = nt.nodes.new("ShaderNodeTexVoronoi")
    vor_m.voronoi_dimensions = "4D"
    vor_m.feature = "F1"
    vor_m.inputs["Scale"].default_value = 3.2
    nt.links.new(stretch.outputs["Vector"], vor_m.inputs["Vector"])
    nt.links.new(n_noise_w.outputs[0], vor_m.inputs["W"])

    vor_inv = nt.nodes.new("ShaderNodeMath")
    vor_inv.operation = "SUBTRACT"
    vor_inv.inputs[0].default_value = 1.0
    nt.links.new(vor_m.outputs["Distance"], vor_inv.inputs[1])

    noise_dirt = nt.nodes.new("ShaderNodeTexNoise")
    noise_dirt.noise_dimensions = "4D"
    noise_dirt.inputs["Scale"].default_value = 3.4
    noise_dirt.inputs["Detail"].default_value = 6.0
    noise_dirt.inputs["Roughness"].default_value = 0.68
    nt.links.new(stretch.outputs["Vector"], noise_dirt.inputs["Vector"])
    nt.links.new(n_noise_w.outputs[0], noise_dirt.inputs["W"])

    mix_d = nt.nodes.new("ShaderNodeMix")
    mix_d.data_type = "FLOAT"
    mix_d.inputs["Factor"].default_value = 0.48
    nt.links.new(vor_inv.outputs["Value"], mix_d.inputs["A"])
    nt.links.new(noise_dirt.outputs["Fac"], mix_d.inputs["B"])

    d_mul = nt.nodes.new("ShaderNodeMath")
    d_mul.operation = "MULTIPLY"
    nt.links.new(attr_d.outputs["Fac"], d_mul.inputs[0])
    nt.links.new(mix_d.outputs["Result"], d_mul.inputs[1])

    d_crisp = nt.nodes.new("ShaderNodeMapRange")
    d_crisp.interpolation_type = "SMOOTHSTEP"
    d_crisp.inputs["From Min"].default_value = 0.24
    d_crisp.inputs["From Max"].default_value = 0.46
    d_crisp.inputs["To Min"].default_value = 0.0
    d_crisp.inputs["To Max"].default_value = 1.0
    nt.links.new(d_mul.outputs["Value"], d_crisp.inputs["Value"])

    d_veil = nt.nodes.new("ShaderNodeMapRange")
    d_veil.interpolation_type = "SMOOTHSTEP"
    d_veil.inputs["From Min"].default_value = 0.05
    d_veil.inputs["From Max"].default_value = 0.44
    d_veil.inputs["To Min"].default_value = 0.0
    d_veil.inputs["To Max"].default_value = 0.16
    nt.links.new(d_mul.outputs["Value"], d_veil.inputs["Value"])

    d_comb = nt.nodes.new("ShaderNodeMath")
    d_comb.operation = "ADD"
    nt.links.new(d_crisp.outputs["Result"], d_comb.inputs[0])
    nt.links.new(d_veil.outputs["Result"], d_comb.inputs[1])

    d_final = nt.nodes.new("ShaderNodeMath")
    d_final.operation = "MULTIPLY"
    nt.links.new(d_comb.outputs["Value"], d_final.inputs[0])
    nt.links.new(n_density_scale.outputs[0], d_final.inputs[1])
    nt.links.new(d_final.outputs["Value"], pv.inputs["Density"])

    # Sculpted sunlit earth-grey & warm tan dust billows (high internal 3D relief!)
    dirt_ramp = nt.nodes.new("ShaderNodeValToRGB")
    dirt_ramp.color_ramp.elements[0].position = 0.18
    dirt_ramp.color_ramp.elements[0].color = (0.14, 0.13, 0.12, 1.0)
    e_mid = dirt_ramp.color_ramp.elements.new(0.50)
    e_mid.color = (0.38, 0.35, 0.31, 1.0)
    dirt_ramp.color_ramp.elements[2].position = 0.84
    dirt_ramp.color_ramp.elements[2].color = (0.74, 0.70, 0.64, 1.0)
    nt.links.new(mix_d.outputs["Result"], dirt_ramp.inputs["Fac"])
    nt.links.new(dirt_ramp.outputs["Color"], pv.inputs["Color"])
    pv.inputs["Anisotropy"].default_value = 0.34

    z_mask = nt.nodes.new("ShaderNodeMapRange")
    z_mask.inputs["From Min"].default_value = 0.0
    z_mask.inputs["From Max"].default_value = 1.35
    z_mask.inputs["To Min"].default_value = 1.0
    z_mask.inputs["To Max"].default_value = 0.0
    nt.links.new(sep_xyz.outputs["Z"], z_mask.inputs["Value"])

    flash_n = nt.nodes.new("ShaderNodeMath")
    flash_n.operation = "MULTIPLY"
    nt.links.new(z_mask.outputs["Result"], flash_n.inputs[0])
    nt.links.new(d_crisp.outputs["Result"], flash_n.inputs[1])

    flash_s = nt.nodes.new("ShaderNodeMath")
    flash_s.operation = "MULTIPLY"
    nt.links.new(flash_n.outputs["Value"], flash_s.inputs[0])
    nt.links.new(n_fire_amount.outputs[0], flash_s.inputs[1])

    pv.inputs["Emission Color"].default_value = (1.0, 0.22, 0.012, 1.0)
    nt.links.new(flash_s.outputs["Value"], pv.inputs["Emission Strength"])

    return mat


def simulate_fireball_parcels(seed=42):
    """Billowing 3D cauliflower mushroom + wide sweeping misty ground skirt (Refs 04-08)."""
    rng = random.Random(seed)
    parcels = []

    for i in range(18):
        ang = (i / 18.0) * math.tau + rng.uniform(-0.18, 0.18)
        ring_r = rng.uniform(0.22, 0.96)
        parcels.append({
            "x0": math.cos(ang) * 0.16,
            "y0": math.sin(ang) * 0.16,
            "z0": rng.uniform(0.26, 0.58),
            "vx": math.cos(ang) * ring_r * 1.45,
            "vy": math.sin(ang) * ring_r * 1.45,
            "vz": rng.uniform(1.65, 2.95),
            "r0": rng.uniform(0.36, 0.50),
            "r1": rng.uniform(0.84, 1.18),
            "drag": rng.uniform(1.65, 2.25),
            "buoy": rng.uniform(0.45, 0.85),
            "drift_x": math.cos(ang) * rng.uniform(0.08, 0.25),
            "drift_y": math.sin(ang) * rng.uniform(0.08, 0.25),
        })

    for i in range(10):
        ang = rng.uniform(0, math.tau)
        parcels.append({
            "x0": math.cos(ang) * rng.uniform(0.05, 0.28),
            "y0": math.sin(ang) * rng.uniform(0.05, 0.28),
            "z0": rng.uniform(0.20, 0.50),
            "vx": math.cos(ang) * rng.uniform(0.15, 0.65),
            "vy": math.sin(ang) * rng.uniform(0.15, 0.65),
            "vz": rng.uniform(0.60, 1.70),
            "r0": rng.uniform(0.36, 0.52),
            "r1": rng.uniform(0.72, 1.02),
            "drag": rng.uniform(1.85, 2.45),
            "buoy": rng.uniform(0.30, 0.55),
            "drift_x": math.cos(ang) * 0.10,
            "drift_y": math.sin(ang) * 0.10,
        })

    for i in range(14):
        ang = (i / 14.0) * math.tau + rng.uniform(-0.15, 0.15)
        spd = rng.uniform(1.45, 2.45)
        parcels.append({
            "x0": math.cos(ang) * 0.26,
            "y0": math.sin(ang) * 0.26,
            "z0": rng.uniform(0.18, 0.36),
            "vx": math.cos(ang) * spd,
            "vy": math.sin(ang) * spd,
            "vz": rng.uniform(0.12, 0.45),
            "r0": rng.uniform(0.28, 0.42),
            "r1": rng.uniform(0.70, 0.98),
            "drag": rng.uniform(2.00, 2.65),
            "buoy": rng.uniform(0.08, 0.22),
            "drift_x": math.cos(ang) * 0.22,
            "drift_y": math.sin(ang) * 0.22,
        })
    return parcels


def simulate_dirt_parcels(seed=204):
    """Continuously rising, billowing, outward-blooming & shredding dust plume (ZERO static shark-fin!)."""
    rng = random.Random(seed)
    parcels = []

    # 1) Balanced multi-lobed rising dust crown (rolls upward AND expands outward continuously!)
    for i in range(18):
        ang = (i / 18.0) * math.tau + rng.uniform(-0.22, 0.22)
        spread = rng.uniform(0.28, 0.95)
        vz = rng.uniform(1.65, 3.25)
        parcels.append({
            "x0": math.cos(ang) * 0.14,
            "y0": math.sin(ang) * 0.14,
            "z0": rng.uniform(0.18, 0.46),
            "vx": math.cos(ang) * spread,
            "vy": math.sin(ang) * spread,
            "vz": vz,
            "r0": rng.uniform(0.28, 0.42),
            "r1": rng.uniform(0.76, 1.12),
            "drag": rng.uniform(1.05, 1.55),
            "buoy": rng.uniform(0.25, 0.65),
            "drift_x": math.cos(ang) * rng.uniform(0.24, 0.52),
            "drift_y": math.sin(ang) * rng.uniform(0.24, 0.52),
        })

    # 1b) Cohesive central rising dust stem so mid-frames (f16-26) never open a hollow center gap
    for i in range(6):
        ang = rng.uniform(0, math.tau)
        parcels.append({
            "x0": math.cos(ang) * rng.uniform(0.04, 0.18),
            "y0": math.sin(ang) * rng.uniform(0.04, 0.18),
            "z0": rng.uniform(0.22, 0.48),
            "vx": math.cos(ang) * rng.uniform(0.10, 0.35),
            "vy": math.sin(ang) * rng.uniform(0.10, 0.35),
            "vz": rng.uniform(1.10, 2.35),
            "r0": rng.uniform(0.30, 0.42),
            "r1": rng.uniform(0.74, 1.02),
            "drag": rng.uniform(1.25, 1.75),
            "buoy": rng.uniform(0.18, 0.45),
            "drift_x": math.cos(ang) * 0.10,
            "drift_y": math.sin(ang) * 0.10,
        })

    # 2) Fanning outward billowing shoulders that open like a flower over time
    for i in range(12):
        ang = (i / 12.0) * math.tau + rng.uniform(-0.18, 0.18)
        elev = rng.uniform(0.42, 0.85)
        spd = rng.uniform(1.6, 2.6)
        parcels.append({
            "x0": math.cos(ang) * 0.18,
            "y0": math.sin(ang) * 0.18,
            "z0": 0.24,
            "vx": math.cos(ang) * math.cos(elev) * spd,
            "vy": math.sin(ang) * math.cos(elev) * spd,
            "vz": math.sin(elev) * spd,
            "r0": rng.uniform(0.24, 0.36),
            "r1": rng.uniform(0.68, 0.98),
            "drag": rng.uniform(1.25, 1.80),
            "buoy": rng.uniform(0.05, 0.30),
            "drift_x": math.cos(ang) * rng.uniform(0.28, 0.55),
            "drift_y": math.sin(ang) * rng.uniform(0.28, 0.55),
        })

    # 3) Sweeping misty ground dust skirt
    for i in range(14):
        ang = (i / 14.0) * math.tau + rng.uniform(-0.15, 0.15)
        spd = rng.uniform(1.50, 2.40)
        parcels.append({
            "x0": math.cos(ang) * 0.24,
            "y0": math.sin(ang) * 0.24,
            "z0": rng.uniform(0.16, 0.34),
            "vx": math.cos(ang) * spd,
            "vy": math.sin(ang) * spd,
            "vz": rng.uniform(0.15, 0.45),
            "r0": rng.uniform(0.26, 0.38),
            "r1": rng.uniform(0.72, 1.02),
            "drag": rng.uniform(1.50, 2.10),
            "buoy": rng.uniform(0.12, 0.28),
            "drift_x": math.cos(ang) * 0.35,
            "drift_y": math.sin(ang) * 0.35,
        })
    return parcels


def eval_parcel(p, t_sec):
    k = p["drag"]
    m = (1.0 - math.exp(-k * t_sec)) / k
    x = p["x0"] + p["vx"] * m + p.get("drift_x", 0.0) * t_sec
    y = p["y0"] + p["vy"] * m + p.get("drift_y", 0.0) * t_sec
    z = p["z0"] + p["vz"] * m + 0.5 * p["buoy"] * t_sec * t_sec
    z = max(0.18, z)
    grow = math.sqrt(min(1.0, t_sec / 1.85))
    r = p["r0"] + (p["r1"] - p["r0"]) * grow
    return x, y, z, r


def render_flipbook(kind, frames_to_render, res_px, out_atlas_path, preview_only=False, clean_cache=False):
    t_start = time.time()
    scene = clear_scene()
    if kind == "fireball":
        setup_lighting_and_camera(scene, res_px, cam_dist=11.0, cam_z=4.0, look_z=1.42, ortho_scale=4.55)
        mat = build_fireball_material()
        parcels = simulate_fireball_parcels(seed=42)
        total_sim_sec = 2.05
    else:
        setup_lighting_and_camera(scene, res_px, cam_dist=11.0, cam_z=4.0, look_z=1.50, ortho_scale=4.70)
        mat = build_dirt_plume_material()
        parcels = simulate_dirt_parcels(seed=204)
        total_sim_sec = 2.00

    mb_data = bpy.data.metaballs.new("BlastMB")
    mb_data.resolution = 0.14
    mb_data.render_resolution = 0.11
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
    m2v.interior_band_width = 0.42
    m2v.density = 1.35

    tex_big = bpy.data.textures.new("BillowBig", type="CLOUDS")
    tex_big.noise_basis = "VORONOI_F1"
    tex_big.noise_scale = 0.58
    tex_big.noise_depth = 3
    disp_big = vol_obj.modifiers.new("DispBig", "VOLUME_DISPLACE")
    disp_big.texture = tex_big
    disp_big.texture_map_mode = "OBJECT"
    disp_big.strength = 0.48
    disp_big.texture_mid_level = (0.48, 0.48, 0.48)

    tex_fine = bpy.data.textures.new("BillowFine", type="CLOUDS")
    tex_fine.noise_basis = "IMPROVED_PERLIN"
    tex_fine.noise_scale = 0.24
    tex_fine.noise_depth = 3
    disp_fine = vol_obj.modifiers.new("DispFine", "VOLUME_DISPLACE")
    disp_fine.texture = tex_fine
    disp_fine.texture_map_mode = "OBJECT"
    disp_fine.strength = 0.26
    disp_fine.texture_mid_level = (0.50, 0.50, 0.50)

    bpy.ops.object.empty_add(type="PLAIN_AXES", location=(0, 0, 0))
    disp_empty = bpy.context.active_object
    disp_big.texture_map_object = disp_empty
    disp_fine.texture_map_object = disp_empty

    nt = mat.node_tree
    tmp_dir = PREVIEW_DIR / f"tmp_{kind}"
    if clean_cache and tmp_dir.exists():
        shutil.rmtree(tmp_dir, ignore_errors=True)
    tmp_dir.mkdir(parents=True, exist_ok=True)
    rendered_images = {}

    for fi in frames_to_render:
        u = fi / 35.0
        t_sec = 0.04 + u * total_sim_sec
        frame_path = tmp_dir / f"f{fi:02d}.png"
        need_render = True
        if not preview_only and not clean_cache and frame_path.is_file() and frame_path.stat().st_size > 2000:
            im_check = Image.open(frame_path)
            if im_check.size == (res_px, res_px):
                need_render = False
        if need_render:
            bloom = 0.52 + 0.52 * min(1.0, (fi + 1) / 4.5)
            for p, e in zip(parcels, elems):
                x, y, z, r = eval_parcel(p, t_sec)
                e.co = (x, y, z)
                e.radius = r * bloom

            disp_empty.location = (0.0, 0.0, -u * 2.15)
            disp_big.strength = 0.30 + 0.48 * math.sqrt(u)
            disp_fine.strength = 0.18 + 0.32 * u

            deps = bpy.context.evaluated_depsgraph_get()
            mb_eval = mb_obj.evaluated_get(deps)
            new_mesh = bpy.data.meshes.new_from_object(mb_eval)
            old_mesh = mesh_obj.data
            mesh_obj.data = new_mesh
            bpy.data.meshes.remove(old_mesh)

            nt.nodes["NoiseShiftZ"].outputs[0].default_value = u * 2.60
            nt.nodes["NoiseTimeW"].outputs[0].default_value = u * 2.10

            if kind == "fireball":
                # Smooth 36-frame density evolution (keeps wispy sunlit grey smoke alive through frame 35!)
                if u < 0.16:
                    dens = 18.5
                elif u < 0.72:
                    dens = 18.5 - (u - 0.16) * 11.5
                else:
                    fade_t = min(1.0, max(0.0, (u - 0.72) / 0.28))
                    dens = max(1.6, 12.06 * (max(0.0, 1.0 - fade_t * 0.82) ** 1.35))
                nt.nodes["DensityScale"].outputs[0].default_value = dens

                # Core rises gently in lower-middle belly while sculpted sunlit grey/charcoal outer lobes frame it!
                nt.nodes["CoreZ"].outputs[0].default_value = 0.65 + u * 1.10
                nt.nodes["FireRadius"].outputs[0].default_value = 1.42 + u * 0.42
                # Smooth monotonic cooling: blazing flash (f00-04) -> rich orange-in-charcoal billows (f05-18, Refs 04-06)
                # -> glowing amber lower crevices in sunlit grey smoke (f19-26, Ref 08p3) -> airy translucent grey smoke (f27-35)
                if u < 0.10:
                    k = u / 0.10
                    fire_amt = 22.0 - k * 4.0
                    sss_amt = 3.2 - k * 0.3
                    fire_th = 0.08 + k * 0.06
                elif u < 0.58:
                    k = (u - 0.10) / 0.48
                    fire_amt = 5.0 + 13.0 * (max(0.0, 1.0 - k) ** 1.35)
                    sss_amt = 1.25 + 1.65 * (max(0.0, 1.0 - k) ** 1.20)
                    fire_th = 0.14 + k * 0.13
                elif u < 0.78:
                    k = (u - 0.58) / 0.20
                    fire_amt = 5.0 * (max(0.0, 1.0 - k) ** 1.65)
                    sss_amt = 1.25 * (max(0.0, 1.0 - k) ** 1.55)
                    fire_th = 0.27 + k * 0.18
                else:
                    fire_amt = 0.0
                    sss_amt = 0.0
                    fire_th = 0.55
                nt.nodes["FireAmount"].outputs[0].default_value = fire_amt
                nt.nodes["SubsurfaceGlow"].outputs[0].default_value = sss_amt
                nt.nodes["FireThresh"].outputs[0].default_value = fire_th
            else:
                if u < 0.16:
                    dens = 15.5
                elif u < 0.72:
                    dens = 15.5 - (u - 0.16) * 9.5
                else:
                    fade_t = min(1.0, max(0.0, (u - 0.72) / 0.28))
                    dens = max(1.4, 10.18 * (max(0.0, 1.0 - fade_t * 0.82) ** 1.35))
                nt.nodes["DensityScale"].outputs[0].default_value = dens

                if u < 0.20:
                    k = u / 0.20
                    flash = 10.0 * (max(0.0, 1.0 - k) ** 1.55)
                else:
                    flash = 0.0
                nt.nodes["FireAmount"].outputs[0].default_value = flash

            scene.render.filepath = str(frame_path)
            bpy.ops.render.render(write_still=True)

        img = Image.open(frame_path).convert("RGBA")
        arr = np.array(img, dtype=np.float32) / 255.0

        # Shape alpha: airy translucent wispy perimeter (max 0.86 smoke, 0.96 blazing core),
        # and gentle dissipation on frames 31..35 (NO blank frames 34-35!)
        warmth = np.clip((arr[:, :, 0] - arr[:, :, 2]) * 2.5, 0.0, 1.0) * np.clip((arr[:, :, 0] - 0.30) * 2.5, 0.0, 1.0)
        a_raw = arr[:, :, 3]
        a_smoke = np.clip((a_raw ** 1.15) * 0.86, 0.0, 0.86)
        a_fire = np.clip((a_raw ** 0.92) * 0.96, 0.0, 0.96)
        arr[:, :, 3] = a_smoke * (1.0 - warmth) + a_fire * warmth

        h, w = arr.shape[:2]
        yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
        nx = np.abs((xx / (w - 1)) * 2.0 - 1.0)
        ny = np.abs((yy / (h - 1)) * 2.0 - 1.0)
        edge = np.maximum(nx, ny)
        margin_mask = np.clip((1.0 - edge) / 0.065, 0.0, 1.0)
        margin_mask = margin_mask * margin_mask * (3.0 - 2.0 * margin_mask)
        arr[:, :, 3] *= margin_mask

        # Gentle dissipation across frames 29..35 so frame 35 still has soft fading smoke wisps (never empty!)
        if fi >= 29:
            tail = max(0.14, 1.0 - (fi - 28) / 8.2)
            arr[:, :, 3] *= tail

        rendered_images[fi] = Image.fromarray((np.clip(arr, 0.0, 1.0) * 255.0).astype(np.uint8), "RGBA")
        print(f"[{kind}] frame {fi:02d}/35 done ({time.time() - t_start:.1f}s elapsed)", flush=True)

    if preview_only:
        n = len(frames_to_render)
        sheet = Image.new("RGB", (res_px * n, res_px), (94, 108, 92))
        yy_c, xx_c = np.mgrid[0:res_px, 0:res_px]
        chk = (((xx_c // 24) + (yy_c // 24)) % 2).astype(np.float32)
        bg_arr = np.zeros((res_px, res_px, 3), dtype=np.uint8)
        bg_arr[:, :, 0] = (92 + chk * 22).astype(np.uint8)
        bg_arr[:, :, 1] = (104 + chk * 24).astype(np.uint8)
        bg_arr[:, :, 2] = (92 + chk * 20).astype(np.uint8)
        bg_tpl = Image.fromarray(bg_arr, "RGB")
        for idx, fi in enumerate(frames_to_render):
            tile = rendered_images[fi]
            bg = bg_tpl.copy()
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
        yy_c, xx_c = np.mgrid[0:atlas.size[1], 0:atlas.size[0]]
        chk = (((xx_c // 32) + (yy_c // 32)) % 2).astype(np.float32)
        bg_arr = np.zeros((atlas.size[1], atlas.size[0], 3), dtype=np.uint8)
        bg_arr[:, :, 0] = (92 + chk * 22).astype(np.uint8)
        bg_arr[:, :, 1] = (104 + chk * 24).astype(np.uint8)
        bg_arr[:, :, 2] = (92 + chk * 20).astype(np.uint8)
        bg = Image.fromarray(bg_arr, "RGB")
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
    """Generate organic billowing misty ground dust skirt (Ref 06!) + soft radial dark scorch (Ref 08!)."""
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    N = 1024
    yy, xx = np.mgrid[0:N, 0:N].astype(np.float32)
    ux = (xx / (N - 1)) * 2.0 - 1.0
    uy = (yy / (N - 1)) * 2.0 - 1.0
    r = np.sqrt(ux * ux + uy * uy)
    ang = np.arctan2(uy, ux)

    # 1) T_Explosion_ShockRing.png: ORGANIC billowing misty pale-grey ground dust skirt (ZERO thin geometric circle!)
    n1 = fbm_2d(N, 6, 4, 701)
    n2 = fbm_2d(N, 5, 11, 709)
    n3 = fbm_2d(N, 4, 24, 719)
    lobes = 0.5 + 0.5 * np.sin(ang * 7.0 + n1 * 4.5) * np.cos(ang * 5.0 - n2 * 3.5)
    r_warp = r + (n1 - 0.5) * 0.24 + (n2 - 0.5) * 0.10 - lobes * 0.08
    # Broad puffy misty collar spreading organically across ground (0.20 .. 0.88)
    mist_body = np.exp(-((r_warp - 0.52) / 0.28) ** 2) * np.clip((n1 * 0.55 + n2 * 0.45 + n3 * 0.35 - 0.28) * 2.1, 0.0, 1.0)
    mist_edge = np.exp(-((r_warp - 0.72) / 0.16) ** 2) * np.clip((n2 * 0.7 + n3 * 0.6 - 0.35) * 1.9, 0.0, 1.0)
    edge_cut = np.clip((0.96 - r) / 0.14, 0.0, 1.0)
    alpha = np.clip((mist_body * 0.56 + mist_edge * 0.42) * edge_cut, 0.0, 0.68)
    shade = 0.60 + 0.26 * n2 + 0.12 * n3
    col_r = np.clip(shade * 1.00, 0.0, 1.0)
    col_g = np.clip(shade * 0.97, 0.0, 1.0)
    col_b = np.clip(shade * 0.92, 0.0, 1.0)
    shock = np.stack([col_r, col_g, col_b, alpha], axis=-1)
    Image.fromarray((np.clip(shock, 0.0, 1.0) * 255.0).astype(np.uint8), "RGBA").save(OUT_DIR / "T_Explosion_ShockRing.png")

    # 2) T_Explosion_Crater.png: wide, soft, feathered radial blast scorch matching Ref 08 panels 2 & 3!
    c1 = fbm_2d(N, 6, 4, 911)
    c2 = fbm_2d(N, 5, 12, 929)
    rays = 0.5 + 0.5 * np.sin(ang * 13.0 + c1 * 5.2) * np.cos(ang * 9.0 - c2 * 4.2)
    r_crater = r + (c1 - 0.5) * 0.22 + (c2 - 0.5) * 0.09 - rays * 0.09
    core = np.clip((0.36 - r_crater) / 0.28, 0.0, 1.0) ** 1.3
    scorch = np.clip((0.92 - r_crater) / 0.66, 0.0, 1.0) ** 1.75 * (0.38 + 0.62 * rays)
    edge_c = np.clip((0.97 - r) / 0.12, 0.0, 1.0)
    c_alpha = np.clip((core * 0.68 + scorch * 0.54) * edge_c, 0.0, 0.74)
    cr_r = 0.08 + (1.0 - core) * (0.14 + 0.10 * c2)
    cr_g = 0.075 + (1.0 - core) * (0.125 + 0.09 * c2)
    cr_b = 0.07 + (1.0 - core) * (0.105 + 0.075 * c2)
    crater = np.stack([cr_r, cr_g, cr_b, c_alpha], axis=-1)
    Image.fromarray((np.clip(crater, 0.0, 1.0) * 255.0).astype(np.uint8), "RGBA").save(OUT_DIR / "T_Explosion_Crater.png")
    print("SAVED organic T_Explosion_ShockRing.png & soft radial T_Explosion_Crater.png", flush=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--preview", action="store_true", help="Render 4 key frames per flipbook quickly for inspection.")
    parser.add_argument("--only", choices=["all", "fireball", "dirt", "decals"], default="all")
    parser.add_argument("--res", type=int, default=320, help="Per-frame tile resolution (320 -> 1920x1920 6x6 atlas).")
    parser.add_argument("--clean", action="store_true", help="Clear cached tmp frames before rendering.")
    args = parser.parse_args()

    frames = [3, 12, 22, 32] if args.preview else list(range(36))
    if args.only in ("all", "decals"):
        generate_shockwave_and_crater()
    if args.only in ("all", "fireball"):
        render_flipbook("fireball", frames, args.res, OUT_DIR / "T_Explosion_Fireball_6x6.png",
                        preview_only=args.preview, clean_cache=args.clean)
    if args.only in ("all", "dirt"):
        render_flipbook("dirt", frames, args.res, OUT_DIR / "T_Explosion_DirtPlume_6x6.png",
                        preview_only=args.preview, clean_cache=args.clean)


if __name__ == "__main__":
    main()
