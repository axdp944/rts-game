"""Author high-detail AGM-114 Hellfire missile & Hydra-70 2.75" rocket 3D assets + IR flare audio.

Run with the project's Blender Python interpreter:
  Intermediate\\ApacheArtPython\\Scripts\\python.exe Tools\\create_riverfront_apache_ordnance.py

Canonical coordinates (matching SM_US_AT4_Rocket / SM_OPFOR_RPGRocket):
  - Metres, Z-up, +X forward (nose/seeker/fuze), -X rear (rocket motor exhaust nozzle).
  - Exports GLBs to SourceAssets/Riverfront/ApacheOrdnance/
  - Renders Cycles studio review sheets to ReferenceArchive/Riverfront/Apache/ordnance-review-01/
  - Generates 48 kHz 16-bit mono IR flare squib-pop + magnesium-hiss WAVs in Tools/RiverfrontAudio/
"""

from __future__ import annotations

import math
import wave
from pathlib import Path

import bpy
import bmesh
import numpy as np
from mathutils import Vector
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "SourceAssets/Riverfront/ApacheOrdnance"
REVIEW = ROOT / "ReferenceArchive/Riverfront/Apache/ordnance-review-01"
AUDIO_DIR = ROOT / "Tools/RiverfrontAudio"


def clear_scene() -> None:
    bpy.ops.wm.read_factory_settings(use_empty=True)


def make_mat(
    name: str,
    color: tuple[float, float, float],
    metallic: float = 0.0,
    roughness: float = 0.5,
    coat: float = 0.0,
    emission: tuple[float, float, float] | None = None,
    emission_strength: float = 0.0,
) -> bpy.types.Material:
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (*color, 1.0)
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness
    if "Coat Weight" in bsdf.inputs and coat > 0.0:
        bsdf.inputs["Coat Weight"].default_value = coat
    if emission is not None and emission_strength > 0.0:
        bsdf.inputs["Emission Color"].default_value = (*emission, 1.0)
        bsdf.inputs["Emission Strength"].default_value = emission_strength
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
    segs: int = 32,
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


def add_fin_radial(
    name: str,
    pts_2d: list[tuple[float, float]],
    thickness: float,
    angle_rad: float,
    mat: bpy.types.Material,
) -> bpy.types.Object:
    c = math.cos(angle_rad)
    s = math.sin(angle_rad)
    bm = bmesh.new()
    va = []
    vb = []
    t = thickness * 0.5
    for x, r in pts_2d:
        va.append(bm.verts.new((x, c * r - s * t, s * r + c * t)))
        vb.append(bm.verts.new((x, c * r + s * t, s * r - c * t)))
    bm.faces.new(va)
    bm.faces.new(list(reversed(vb)))
    n = len(pts_2d)
    for k in range(n):
        kn = (k + 1) % n
        bm.faces.new((va[k], va[kn], vb[kn], vb[k]))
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
    bpy.ops.object.join()
    joined = bpy.context.view_layer.objects.active
    joined.name = final_name
    joined.data.name = final_name
    return joined


def export_glb(obj: bpy.types.Object, out_path: Path) -> None:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(
        filepath=str(out_path),
        export_format="GLB",
        use_selection=True,
        export_yup=True,
        export_apply=True,
    )
    print(f"Exported {out_path} ({out_path.stat().st_size:,} bytes)", flush=True)


# =============================================================================
# 1. AGM-114K/R Hellfire Anti-Armor Laser-Guided Missile (1.63 m x 0.178 m)
# =============================================================================

def build_hellfire() -> bpy.types.Object:
    clear_scene()
    m_black = make_mat("M_Hellfire_Black", (0.045, 0.048, 0.052), metallic=0.18, roughness=0.42)
    m_fin = make_mat("M_Hellfire_Fin", (0.065, 0.068, 0.075), metallic=0.35, roughness=0.36)
    m_seeker = make_mat("M_Hellfire_SeekerGlass", (0.34, 0.24, 0.08), metallic=0.25, roughness=0.08, coat=1.0)
    m_collar = make_mat("M_Hellfire_SeekerRing", (0.38, 0.34, 0.26), metallic=0.82, roughness=0.28)
    m_yellow = make_mat("M_Hellfire_YellowBand", (0.86, 0.68, 0.06), metallic=0.05, roughness=0.38)
    m_brown = make_mat("M_Hellfire_BrownBand", (0.38, 0.17, 0.08), metallic=0.05, roughness=0.42)
    m_nozzle = make_mat("M_Hellfire_Nozzle", (0.24, 0.23, 0.22), metallic=0.88, roughness=0.32)
    m_throat = make_mat("M_Hellfire_Throat", (1.0, 0.55, 0.14), metallic=0.0, roughness=0.4, emission=(1.0, 0.52, 0.12), emission_strength=6.0)

    # Smooth hemispherical optical laser seeker dome (+0.725 .. +0.815 m)
    seeker_pts = []
    dome_r = 0.085
    for k in range(13):
        theta = (math.pi * 0.5) * (k / 12.0)
        x = 0.725 + dome_r * math.sin(theta)
        r = max(0.002, dome_r * math.cos(theta))
        seeker_pts.append((x, r))
    add_lathe_x("HF_SeekerDome", seeker_pts, m_seeker, segs=36, cap_start=True, cap_end=True)

    # Machined anodized optical bezel collar (+0.700 .. +0.728 m)
    add_lathe_x(
        "HF_SeekerCollar",
        [(0.700, 0.0895), (0.720, 0.0895), (0.728, 0.0855)],
        m_collar,
        segs=36,
    )

    # Main matte-black cylindrical missile fuselage (-0.775 .. +0.702 m) with subtle section seams
    add_lathe_x(
        "HF_Body",
        [
            (-0.775, 0.084),
            (-0.755, 0.089),
            (-0.220, 0.089),
            (-0.215, 0.086),
            (-0.205, 0.089),
            (0.295, 0.089),
            (0.300, 0.086),
            (0.310, 0.089),
            (0.702, 0.089),
        ],
        m_black,
        segs=36,
    )

    # Signature yellow HE warhead band (+0.34 .. +0.43 m) & brown rocket motor band (-0.16 .. -0.08 m)
    add_lathe_x("HF_YellowBand", [(0.340, 0.0908), (0.430, 0.0908)], m_yellow, segs=36)
    add_lathe_x("HF_BrownBand", [(-0.160, 0.0908), (-0.080, 0.0908)], m_brown, segs=36)

    # Titanium divergent exhaust nozzle & glowing throat (-0.815 .. -0.770 m)
    add_lathe_x(
        "HF_Nozzle",
        [(-0.815, 0.068), (-0.790, 0.056), (-0.770, 0.084)],
        m_nozzle,
        segs=32,
    )
    add_lathe_x("HF_Throat", [(-0.808, 0.052), (-0.790, 0.044)], m_throat, segs=24)

    # 4 forward small stabilizer strakes + 4 iconic long cruciform strake wings + 4 tail control fins
    for i in range(4):
        ang = i * (math.pi * 0.5) + math.pi * 0.25
        # Forward small nose strakes (+0.48 .. +0.63 m)
        add_fin_radial(
            f"HF_NoseStrake_{i}",
            [(0.48, 0.085), (0.50, 0.132), (0.60, 0.122), (0.63, 0.085)],
            0.008,
            ang,
            m_fin,
        )
        # Signature long narrow AGM-114 mid-to-aft stabilizing wings (-0.64 .. +0.25 m)
        add_fin_radial(
            f"HF_MainWing_{i}",
            [(-0.64, 0.085), (-0.64, 0.205), (-0.18, 0.205), (0.14, 0.168), (0.25, 0.085)],
            0.011,
            ang,
            m_fin,
        )
        # Aft steering control fins (-0.79 .. -0.66 m)
        add_fin_radial(
            f"HF_TailFin_{i}",
            [(-0.79, 0.082), (-0.77, 0.215), (-0.68, 0.210), (-0.66, 0.085)],
            0.010,
            ang,
            m_fin,
        )

    return join_all_meshes("SM_AGM114_Hellfire")


# =============================================================================
# 2. Hydra-70 2.75" Unguided Folding-Fin Aerial Rocket (1.38 m x 0.070 m)
# =============================================================================

def build_hydra70() -> bpy.types.Object:
    clear_scene()
    m_olive = make_mat("M_Hydra_OliveWarhead", (0.17, 0.20, 0.12), metallic=0.12, roughness=0.48)
    m_alum = make_mat("M_Hydra_AlumMotor", (0.64, 0.66, 0.69), metallic=0.86, roughness=0.26)
    m_fuze = make_mat("M_Hydra_SteelFuze", (0.38, 0.40, 0.43), metallic=0.82, roughness=0.30)
    m_yellow = make_mat("M_Hydra_YellowBand", (0.88, 0.70, 0.06), metallic=0.05, roughness=0.38)
    m_fin = make_mat("M_Hydra_TailFin", (0.30, 0.32, 0.35), metallic=0.78, roughness=0.32)
    m_throat = make_mat("M_Hydra_Throat", (1.0, 0.62, 0.16), metallic=0.0, roughness=0.4, emission=(1.0, 0.60, 0.14), emission_strength=6.5)

    # Pointed conical M423 point-detonating nose fuze (+0.53 .. +0.69 m)
    add_lathe_x(
        "HY_Fuze",
        [(0.530, 0.035), (0.625, 0.022), (0.678, 0.008), (0.690, 0.003)],
        m_fuze,
        segs=28,
    )

    # Olive-drab M151 10-lb HE warhead cylinder (+0.21 .. +0.535 m)
    add_lathe_x(
        "HY_Warhead",
        [(0.210, 0.0355), (0.535, 0.0355)],
        m_olive,
        segs=28,
    )
    add_lathe_x("HY_YellowBand", [(0.420, 0.0365), (0.485, 0.0365)], m_yellow, segs=28)

    # Brushed aluminum Mk 66 Mod 4 rocket motor body (-0.645 .. +0.212 m)
    add_lathe_x(
        "HY_MotorTube",
        [(-0.645, 0.0345), (-0.610, 0.0355), (0.212, 0.0355)],
        m_alum,
        segs=28,
    )

    # Steel exhaust nozzle & glowing throat (-0.690 .. -0.640 m)
    add_lathe_x(
        "HY_Nozzle",
        [(-0.690, 0.031), (-0.665, 0.024), (-0.640, 0.0345)],
        m_fuze,
        segs=24,
    )
    add_lathe_x("HY_Throat", [(-0.684, 0.023), (-0.668, 0.018)], m_throat, segs=20)

    # 3 deployed wrap-around tail stabilizer fins (120 deg spacing, -0.675 .. -0.515 m)
    for i in range(3):
        ang = i * (2.0 * math.pi / 3.0) + math.pi / 6.0
        add_fin_radial(
            f"HY_Fin_{i}",
            [(-0.675, 0.030), (-0.668, 0.118), (-0.548, 0.112), (-0.515, 0.033)],
            0.005,
            ang,
            m_fin,
        )

    return join_all_meshes("SM_Hydra70_Rocket")


# =============================================================================
# 3. Cycles Studio Review Sheet Renderer
# =============================================================================

def aim_camera(cam, target: tuple[float, float, float]) -> None:
    direction = Vector(target) - cam.location
    cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()


def render_review_sheet(obj: bpy.types.Object, title: str, out_path: Path, cam_dist: float) -> None:
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 24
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
    except Exception:
        pass

    scene.render.resolution_x = 900
    scene.render.resolution_y = 540
    scene.render.image_settings.file_format = "PNG"
    scene.view_settings.view_transform = "AgX"

    world = bpy.data.worlds.new("StudioWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes["Background"]
    bg.inputs["Color"].default_value = (0.16, 0.18, 0.22, 1.0)
    bg.inputs["Strength"].default_value = 0.85

    lights = [
        ("KeyLight", (1.6, -2.0, 1.8), 180.0, (1.0, 0.97, 0.92), 1.8),
        ("FillLight", (-1.4, 2.1, 1.2), 95.0, (0.86, 0.92, 1.0), 2.0),
        ("RimLight", (-1.8, -1.0, 1.6), 120.0, (1.0, 0.98, 0.95), 1.5),
    ]
    for lname, loc, energy, col, sz in lights:
        ld = bpy.data.lights.new(lname, type="AREA")
        ld.energy = energy
        ld.color = col
        ld.size = sz
        lo = bpy.data.objects.new(lname, ld)
        scene.collection.objects.link(lo)
        lo.location = loc
        aim_camera(lo, (0.0, 0.0, 0.0))

    cam_data = bpy.data.cameras.new("StudioCam")
    cam_data.lens = 52.0
    cam = bpy.data.objects.new("StudioCam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam

    out_path.parent.mkdir(parents=True, exist_ok=True)
    views = [
        ("side", (0.0, -cam_dist * 1.18, cam_dist * 0.12)),
        ("front_34", (cam_dist * 0.78, -cam_dist * 0.72, cam_dist * 0.34)),
        ("rear_34", (-cam_dist * 0.80, cam_dist * 0.72, cam_dist * 0.34)),
    ]
    panels = []
    for tag, loc in views:
        cam.location = loc
        aim_camera(cam, (0.0, 0.0, 0.0))
        tmp = out_path.parent / f"_{obj.name}_{tag}.png"
        scene.render.filepath = str(tmp)
        bpy.ops.render.render(write_still=True)
        panels.append(Image.open(tmp).convert("RGB"))
        tmp.unlink(missing_ok=True)

    pw, ph = panels[0].size
    header_h = 44
    top_w = pw * 2 + 12
    top_h = ph // 2
    sheet = Image.new("RGB", (top_w, header_h + top_h + ph + 12), (20, 22, 26))
    top_panel = panels[0].crop((0, int(ph * 0.20), pw, int(ph * 0.80))).resize((top_w, top_h), Image.Resampling.LANCZOS)
    sheet.paste(top_panel, (0, header_h))
    sheet.paste(panels[1], (0, header_h + top_h + 12))
    sheet.paste(panels[2], (pw + 12, header_h + top_h + 12))
    draw = ImageDraw.Draw(sheet)
    draw.text((16, 14), title, fill=(235, 220, 175))
    sheet.save(out_path)
    print(f"Rendered studio review: {out_path}", flush=True)


# =============================================================================
# 4. IR Countermeasure Flare Dispenser Audio (SW_FlarePop01.wav & 02.wav)
# =============================================================================

def generate_flare_audio() -> None:
    AUDIO_DIR.mkdir(parents=True, exist_ok=True)
    sr = 48_000
    dur = 1.45
    n = int(sr * dur)
    t = np.arange(n, dtype=np.float64) / sr

    for idx, seed in enumerate((4101, 4207), start=1):
        rng = np.random.default_rng(seed)
        # 1) Sharp squib ejection pop (0..45 ms): snappy mid-bass thump + crisp air crack
        f0 = 185.0 + idx * 14.0
        pop_env = np.exp(-t / 0.011)
        pop = np.sin(2.0 * np.pi * (f0 * np.exp(-t * 14.0)) * t) * pop_env * 0.72
        crack = rng.standard_normal(n) * np.exp(-t / 0.008) * 0.65

        # 2) Roaring magnesium pyrotechnic ignition hiss (15 ms .. 1.40 s)
        raw_hiss = rng.standard_normal(n)
        # Simple 1-pole high-pass + gentle low-pass for authentic flare roar/sizzle
        hp = np.empty_like(raw_hiss)
        hp[0] = raw_hiss[0]
        hp[1:] = raw_hiss[1:] - 0.82 * raw_hiss[:-1]
        hiss_env = np.clip((t - 0.012) / 0.025, 0.0, 1.0) * np.exp(-np.maximum(0.0, t - 0.05) / 0.58)
        # Subtle sputter modulation like burning MTV magnesium flare pellet
        sputter = 0.82 + 0.18 * np.sin(2.0 * np.pi * (29.0 + idx * 5.0) * t + rng.uniform(0, 6.28))
        hiss = hp * hiss_env * sputter * 0.24

        sig = pop + crack + hiss
        sig = np.tanh(sig * 1.15) * 0.86
        pcm = np.clip(sig * 32767.0, -32768.0, 32767.0).astype(np.int16)
        out_wav = AUDIO_DIR / f"SW_FlarePop0{idx}.wav"
        with wave.open(str(out_wav), "wb") as wf:
            wf.setnchannels(1)
            wf.setsampwidth(2)
            wf.setframerate(sr)
            wf.writeframes(pcm.tobytes())
        print(f"Wrote {out_wav} ({out_wav.stat().st_size:,} bytes)", flush=True)


def main() -> None:
    hf = build_hellfire()
    export_glb(hf, ASSETS / "SM_AGM114_Hellfire.glb")
    render_review_sheet(
        hf,
        "SM_AGM114_Hellfire  |  1.63 m x 0.178 m  |  Seeker Dome, Cruciform Strakes, Warhead/Motor Bands",
        REVIEW / "agm114_hellfire_review.png",
        cam_dist=1.85,
    )

    hy = build_hydra70()
    export_glb(hy, ASSETS / "SM_Hydra70_Rocket.glb")
    render_review_sheet(
        hy,
        "SM_Hydra70_Rocket  |  1.38 m x 0.070 m  |  M423 Fuze, M151 Olive Warhead, Mk 66 Aluminum Motor, 3 Tail Fins",
        REVIEW / "hydra70_rocket_review.png",
        cam_dist=1.45,
    )

    generate_flare_audio()


if __name__ == "__main__":
    main()
