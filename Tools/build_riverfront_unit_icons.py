"""Generate crisp graphic faction- & unit-specific tactical HUD icons (256x256 RGBA)
and optionally import them into Unreal Engine 5.8 (/Game/Riverfront/UI/Icons/).

Pure-Python analytical Signed Distance Fields (SDFs): zero external dependencies.

Run standalone for PNGs + visual verification sheet:
  python Tools/build_riverfront_unit_icons.py

Run inside UE 5.8 to generate and import UI textures:
  UnrealEditor-Cmd.exe ModernCombatRTS.uproject -run=pythonscript -script=Tools/build_riverfront_unit_icons.py -nop4 -nosplash -unattended
"""

from __future__ import annotations

import math
import struct
import zlib
from pathlib import Path
from typing import Callable, Iterable, List, Sequence, Tuple

SIZE = 256
DEST_DIR = "/Game/Riverfront/UI/Icons"
SUB_DIR = "Intermediate/RiverfrontSources/UnitIcons"

Vec2 = Tuple[float, float]
RGBA = Tuple[float, float, float, float]  # 0..1 straight RGBA


# =============================================================================
# Pure-Python PNG Writer
# =============================================================================

def _write_png_rgba(path: Path, width: int, height: int, rgba_bytes: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    stride = width * 4
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        s = y * stride
        raw.extend(rgba_bytes[s : s + stride])

    def chunk(tag: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    png = (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", zlib.compress(bytes(raw), 6))
        + chunk(b"IEND", b"")
    )
    path.write_bytes(png)


def _clamp01(v: float) -> float:
    return 0.0 if v < 0.0 else (1.0 if v > 1.0 else v)


def _lerp(a: float, b: float, t: float) -> float:
    return a + (b - a) * t


def _lerp_rgb(c0: Tuple[float, float, float], c1: Tuple[float, float, float], t: float) -> Tuple[float, float, float]:
    t = _clamp01(t)
    return (_lerp(c0[0], c1[0], t), _lerp(c0[1], c1[1], t), _lerp(c0[2], c1[2], t))


def _hex(h: str) -> Tuple[float, float, float]:
    h = h.lstrip("#")
    return (int(h[0:2], 16) / 255.0, int(h[2:4], 16) / 255.0, int(h[4:6], 16) / 255.0)


def _smoothstep(edge0: float, edge1: float, x: float) -> float:
    t = _clamp01((x - edge0) / (edge1 - edge0))
    return t * t * (3.0 - 2.0 * t)


def _over(dst: RGBA, src: RGBA) -> RGBA:
    sa = src[3]
    if sa <= 0.0:
        return dst
    da = dst[3]
    oa = sa + da * (1.0 - sa)
    if oa <= 1e-6:
        return (0.0, 0.0, 0.0, 0.0)
    inv = 1.0 / oa
    return (
        (src[0] * sa + dst[0] * da * (1.0 - sa)) * inv,
        (src[1] * sa + dst[1] * da * (1.0 - sa)) * inv,
        (src[2] * sa + dst[2] * da * (1.0 - sa)) * inv,
        oa,
    )


def _cov(sd: float, aa: float) -> float:
    """Anti-aliased coverage for signed distance (negative inside)."""
    return _clamp01(0.5 - sd / aa)


# =============================================================================
# Analytical 2D Signed Distance Field Primitives
# =============================================================================

def sd_circle(x: float, y: float, cx: float, cy: float, r: float) -> float:
    dx, dy = x - cx, y - cy
    return math.sqrt(dx * dx + dy * dy) - r


def sd_ellipse(x: float, y: float, cx: float, cy: float, rx: float, ry: float) -> float:
    # Scaled distance approximation accurate near boundary
    px = (x - cx) / rx
    py = (y - cy) / ry
    k0 = math.sqrt(px * px + py * py)
    if k0 < 1e-6:
        return -min(rx, ry)
    px2 = px / rx
    py2 = py / ry
    k1 = math.sqrt(px2 * px2 + py2 * py2)
    return k0 * (k0 - 1.0) / k1


def sd_box(x: float, y: float, cx: float, cy: float, hx: float, hy: float, r: float = 0.0) -> float:
    dx = abs(x - cx) - (hx - r)
    dy = abs(y - cy) - (hy - r)
    ox = dx if dx > 0.0 else 0.0
    oy = dy if dy > 0.0 else 0.0
    inside = min(max(dx, dy), 0.0)
    return math.sqrt(ox * ox + oy * oy) + inside - r


def sd_rot_box(x: float, y: float, cx: float, cy: float, hx: float, hy: float, angle_rad: float, r: float = 0.0) -> float:
    c = math.cos(angle_rad)
    s = math.sin(angle_rad)
    px = x - cx
    py = y - cy
    lx = px * c + py * s
    ly = -px * s + py * c
    return sd_box(lx, ly, 0.0, 0.0, hx, hy, r)


def sd_segment(x: float, y: float, ax: float, ay: float, bx: float, by: float, r: float) -> float:
    pax, pay = x - ax, y - ay
    bax, bay = bx - ax, by - ay
    denom = bax * bax + bay * bay
    h = 0.0 if denom < 1e-9 else _clamp01((pax * bax + pay * bay) / denom)
    dx = pax - bax * h
    dy = pay - bay * h
    return math.sqrt(dx * dx + dy * dy) - r


def sd_poly(x: float, y: float, pts: Sequence[Vec2]) -> float:
    """Exact signed distance to a closed polygon (negative inside)."""
    n = len(pts)
    ax, ay = pts[0]
    d = (x - ax) * (x - ax) + (y - ay) * (y - ay)
    s = 1.0
    j = n - 1
    for i in range(n):
        ix, iy = pts[i]
        jx, jy = pts[j]
        ex, ey = jx - ix, jy - iy
        wx, wy = x - ix, y - iy
        denom = ex * ex + ey * ey
        t = 0.0 if denom < 1e-12 else _clamp01((wx * ex + wy * ey) / denom)
        bx = wx - ex * t
        by = wy - ey * t
        dist2 = bx * bx + by * by
        if dist2 < d:
            d = dist2
        c0 = y >= iy
        c1 = y < jy
        c2 = ex * wy > ey * wx
        if (c0 and c1 and c2) or ((not c0) and (not c1) and (not c2)):
            s = -s
        j = i
    return s * math.sqrt(d)


def sd_star5(x: float, y: float, cx: float, cy: float, r_outer: float, r_inner: float) -> float:
    pts: List[Vec2] = []
    for i in range(10):
        ang = -math.pi * 0.5 + i * math.pi / 5.0
        r = r_outer if (i % 2 == 0) else r_inner
        pts.append((cx + math.cos(ang) * r, cy + math.sin(ang) * r))
    return sd_poly(x, y, pts)


def sd_cross(x: float, y: float, cx: float, cy: float, arm_len: float, arm_half_w: float, r: float = 0.004) -> float:
    return min(
        sd_box(x, y, cx, cy, arm_len, arm_half_w, r),
        sd_box(x, y, cx, cy, arm_half_w, arm_len, r),
    )


def sd_ring(x: float, y: float, cx: float, cy: float, r: float, half_t: float) -> float:
    return abs(sd_circle(x, y, cx, cy, r)) - half_t


def _union(*ds: float) -> float:
    return min(ds)


def _sub(a: float, b: float) -> float:
    return a if a > -b else -b


def _inter(a: float, b: float) -> float:
    return a if a > b else b


def _rot_pt(px: float, py: float, cx: float, cy: float, ang_rad: float) -> Vec2:
    c, s = math.cos(ang_rad), math.sin(ang_rad)
    dx, dy = px - cx, py - cy
    return (cx + dx * c - dy * s, cy + dx * s + dy * c)


# =============================================================================
# Faction Badge Frames
# =============================================================================

# US / Allied modern tactical military shield / pentagon crest (y=0.09..0.91)
US_SHIELD_PTS: List[Vec2] = [
    (0.22, 0.095),
    (0.78, 0.095),
    (0.875, 0.19),
    (0.875, 0.56),
    (0.50, 0.905),
    (0.125, 0.56),
    (0.125, 0.19),
]

# OPFOR aggressive chamfered hostile diamond / war-lozenge (y=0.06..0.92)
OPFOR_DIAMOND_PTS: List[Vec2] = [
    (0.50, 0.062),
    (0.925, 0.43),
    (0.925, 0.505),
    (0.50, 0.925),
    (0.075, 0.505),
    (0.075, 0.43),
]


def sd_us_frame(x: float, y: float) -> float:
    return sd_poly(x, y, US_SHIELD_PTS) - 0.018


def sd_opfor_frame(x: float, y: float) -> float:
    return sd_poly(x, y, OPFOR_DIAMOND_PTS) - 0.012


# =============================================================================
# 11 Side- & Unit-Specific Graphic Silhouettes (centered in icon interior)
# =============================================================================

def sym_us_infantry(x: float, y: float) -> float:
    """US ACH tactical combat helmet + NVG mount over crisp horizontal M4 carbine."""
    # ACH helmet shifted up slightly
    hx, hy = 0.50, 0.390
    dome = sd_ellipse(x, y, hx, hy, 0.140, 0.118)
    # Trim bottom curved rim slightly tilted down toward back (distinct ACH silhouette)
    rim_cut = sd_poly(x, y, [
        (0.30, 0.432), (0.43, 0.422), (0.505, 0.462), (0.69, 0.462),
        (0.72, 0.62), (0.28, 0.62),
    ])
    helmet = _sub(dome, rim_cut)
    # Front visor lip on right
    visor = sd_rot_box(x, y, 0.628, 0.395, 0.032, 0.015, 0.28, 0.006)
    # Prominent NVG shroud mount on front brow
    nvg = sd_rot_box(x, y, 0.646, 0.348, 0.018, 0.025, 0.18, 0.004)
    # Ear-cut notch & side accessory rail groove
    ear_cut = sd_circle(x, y, 0.440, 0.426, 0.016)
    rail_cut = sd_segment(x, y, 0.42, 0.382, 0.54, 0.382, 0.007)
    helmet_all = _sub(_union(helmet, visor, nvg), _union(ear_cut, rail_cut))

    # Crisp M4 carbine silhouette horizontally across y = 0.568 (slightly tucked inside shield)
    ry = 0.568
    stock = sd_poly(x, y, [(0.265, ry - 0.013), (0.33, ry - 0.013), (0.33, ry + 0.050), (0.268, ry + 0.058), (0.256, ry + 0.044)])
    buffer_tube = sd_segment(x, y, 0.32, ry, 0.40, ry, 0.014)
    receiver = sd_box(x, y, 0.460, ry + 0.003, 0.072, 0.025, 0.006)
    optic = sd_box(x, y, 0.460, ry - 0.032, 0.036, 0.016, 0.005)
    handguard = sd_box(x, y, 0.585, ry - 0.002, 0.062, 0.019, 0.006)
    barrel = sd_segment(x, y, 0.645, ry - 0.003, 0.745, ry - 0.003, 0.010)
    front_sight = sd_poly(x, y, [(0.655, ry - 0.005), (0.670, ry - 0.042), (0.684, ry - 0.005)])
    muzzle = sd_box(x, y, 0.742, ry - 0.003, 0.012, 0.014, 0.003)
    grip = sd_rot_box(x, y, 0.412, ry + 0.046, 0.013, 0.029, -0.35, 0.005)
    mag = sd_rot_box(x, y, 0.518, ry + 0.050, 0.016, 0.035, 0.16, 0.005)
    rifle = _union(stock, buffer_tube, receiver, optic, handguard, barrel, front_sight, muzzle, grip, mag)

    return _union(helmet_all, rifle)


def sym_us_armor(x: float, y: float) -> float:
    """Modern US armored fighting vehicle / tank facing right (angular wedge turret)."""
    # Slight scale-in for clean breathing room inside shield bevel
    x = 0.50 + (x - 0.50) / 0.90
    y = 0.47 + (y - 0.47) / 0.90
    # Main gun barrel pointing right
    gun = sd_segment(x, y, 0.53, 0.422, 0.805, 0.422, 0.016)
    bore_evac = sd_box(x, y, 0.655, 0.422, 0.036, 0.023, 0.007)
    # Angular modern turret (low-slung wedge silhouette)
    turret = sd_poly(x, y, [
        (0.245, 0.478),
        (0.275, 0.376),
        (0.515, 0.372),
        (0.605, 0.432),
        (0.560, 0.482),
    ]) - 0.006
    cupola = sd_box(x, y, 0.39, 0.352, 0.036, 0.018, 0.005)
    antenna = sd_segment(x, y, 0.285, 0.375, 0.268, 0.298, 0.007)
    # Sloped hull & armored side skirts
    hull = sd_poly(x, y, [
        (0.195, 0.560),
        (0.228, 0.482),
        (0.640, 0.482),
        (0.745, 0.535),
        (0.708, 0.585),
        (0.220, 0.585),
    ]) - 0.008
    # Continuous heavy track band
    track = sd_box(x, y, 0.460, 0.605, 0.260, 0.062, 0.058)
    # Crisp roadwheel cutouts inside track
    wheels = 999.0
    for wx in (0.275, 0.350, 0.424, 0.498, 0.572, 0.646):
        wheels = min(wheels, sd_circle(x, y, wx, 0.608, 0.026))
    seam = sd_box(x, y, 0.440, 0.484, 0.215, 0.009, 0.002)
    body = _union(gun, bore_evac, turret, cupola, antenna, hull, track)
    body = _sub(body, seam)
    return _sub(body, wheels) * 0.90


def sym_us_humvee(x: float, y: float) -> float:
    """US HMMWV (Humvee) side silhouette facing right with roof Mk 19 gun turret."""
    x = 0.50 + (x - 0.50) / 0.91
    y = 0.47 + (y - 0.47) / 0.91
    # Main body: sloped hood, boxy armored cab, slant-back rear
    chassis = sd_poly(x, y, [
        (0.215, 0.585),
        (0.215, 0.495),
        (0.298, 0.420),  # slant-back rear
        (0.555, 0.420),  # roof
        (0.605, 0.485),  # windshield rake
        (0.752, 0.498),  # sloped armored hood
        (0.766, 0.585),
    ]) - 0.008
    bumper = sd_box(x, y, 0.770, 0.570, 0.018, 0.022, 0.005)
    # Armored cupola / roof turret + Mk 19 grenade launcher pointing right
    turret = sd_box(x, y, 0.460, 0.390, 0.058, 0.026, 0.006)
    shield = sd_box(x, y, 0.515, 0.368, 0.014, 0.032, 0.004)
    mk19_body = sd_rot_box(x, y, 0.555, 0.358, 0.052, 0.017, -0.05, 0.005)
    mk19_barrel = sd_segment(x, y, 0.60, 0.356, 0.685, 0.350, 0.010)
    # Rear rack antenna (tucked slightly inward)
    ant = sd_segment(x, y, 0.275, 0.448, 0.255, 0.310, 0.007)

    # Windshield & side window cutouts
    win_front = sd_poly(x, y, [
        (0.495, 0.440), (0.546, 0.440), (0.580, 0.484), (0.495, 0.484),
    ])
    win_rear = sd_box(x, y, 0.420, 0.462, 0.052, 0.022, 0.004)
    well_r = sd_circle(x, y, 0.314, 0.592, 0.094)
    well_f = sd_circle(x, y, 0.660, 0.592, 0.094)

    body = _union(chassis, bumper, turret, shield, mk19_body, mk19_barrel, ant)
    body = _sub(body, _union(win_front, win_rear, well_r, well_f))

    tires = _union(sd_circle(x, y, 0.314, 0.602, 0.075), sd_circle(x, y, 0.660, 0.602, 0.075))
    hubs = _union(sd_circle(x, y, 0.314, 0.602, 0.028), sd_circle(x, y, 0.660, 0.602, 0.028))
    return _union(body, _sub(tires, hubs)) * 0.91


def sym_us_mortar(x: float, y: float) -> float:
    """M224 60mm mortar: angled heavy tube, baseplate, bipod, high ballistic shell arc & finned round."""
    # Ground baseline & baseplate
    base = sd_rot_box(x, y, 0.280, 0.655, 0.068, 0.020, 0.0, 0.007)
    # Heavy mortar tube angled ~58 deg up-right
    tube = sd_segment(x, y, 0.280, 0.642, 0.418, 0.418, 0.026)
    collar = sd_rot_box(x, y, 0.362, 0.506, 0.036, 0.018, -0.55, 0.005)
    muzzle = sd_rot_box(x, y, 0.418, 0.418, 0.034, 0.014, -0.55, 0.005)
    # Splayed bipod legs
    leg1 = sd_segment(x, y, 0.368, 0.510, 0.455, 0.662, 0.015)
    leg2 = sd_segment(x, y, 0.362, 0.510, 0.508, 0.648, 0.014)
    feet = _union(sd_box(x, y, 0.455, 0.665, 0.022, 0.011, 0.004), sd_box(x, y, 0.508, 0.650, 0.020, 0.010, 0.004))

    # Crisp separated ballistic arc dots rising from muzzle over to shell
    d1 = sd_circle(x, y, 0.462, 0.356, 0.014)
    d2 = sd_circle(x, y, 0.525, 0.312, 0.014)
    d3 = sd_circle(x, y, 0.598, 0.308, 0.014)
    # Pointed teardrop mortar shell + splayed fins diving cleanly on right side
    sx, sy = _rot_pt(x, y, 0.676, 0.412, -0.96)  # local +X = nose direction down-right
    shell_nose = sd_poly(sx, sy, [
        (0.750, 0.412),
        (0.706, 0.382),
        (0.650, 0.388),
        (0.630, 0.412),
        (0.650, 0.436),
        (0.706, 0.442),
    ]) - 0.004
    fin_top = sd_poly(sx, sy, [(0.642, 0.400), (0.608, 0.374), (0.614, 0.404)])
    fin_bot = sd_poly(sx, sy, [(0.642, 0.424), (0.608, 0.450), (0.614, 0.420)])
    tail_boom = sd_segment(sx, sy, 0.638, 0.412, 0.605, 0.412, 0.009)
    shell = _union(shell_nose, fin_top, fin_bot, tail_boom)

    return _union(base, tube, collar, muzzle, leg1, leg2, feet, d1, d2, d3, shell)


def sym_us_blackhawk(x: float, y: float) -> float:
    """Side-profile UH-60 Black Hawk utility helicopter facing right."""
    x = 0.50 + (x - 0.50) / 0.90 - 0.018
    y = 0.48 + (y - 0.48) / 0.90
    # Wide main rotor blades & mast
    rotor = sd_box(x, y, 0.535, 0.340, 0.300, 0.014, 0.006)
    hub = sd_box(x, y, 0.535, 0.352, 0.028, 0.024, 0.008)
    mast = sd_box(x, y, 0.535, 0.398, 0.016, 0.036, 0.005)
    # Streamlined UH-60 fuselage
    fuse = sd_poly(x, y, [
        (0.220, 0.485),
        (0.415, 0.455),
        (0.455, 0.415),
        (0.605, 0.415),
        (0.690, 0.455),
        (0.768, 0.525),
        (0.745, 0.562),
        (0.610, 0.575),
        (0.405, 0.565),
        (0.215, 0.515),
    ]) - 0.010
    fin = sd_poly(x, y, [
        (0.220, 0.498),
        (0.168, 0.378),
        (0.230, 0.378),
        (0.270, 0.495),
    ]) - 0.006
    tail_rotor = sd_ring(x, y, 0.196, 0.412, 0.048, 0.010)
    tail_blade = sd_segment(x, y, 0.164, 0.382, 0.228, 0.442, 0.009)
    main_strut = sd_segment(x, y, 0.600, 0.565, 0.630, 0.625, 0.011)
    main_wheel = sd_circle(x, y, 0.635, 0.632, 0.028)
    tail_wheel = sd_circle(x, y, 0.258, 0.558, 0.017)

    cockpit = sd_poly(x, y, [(0.625, 0.442), (0.682, 0.464), (0.715, 0.512), (0.625, 0.512)])
    door = sd_box(x, y, 0.520, 0.506, 0.056, 0.038, 0.006)
    body = _union(rotor, hub, mast, fuse, fin, tail_rotor, tail_blade, main_strut, main_wheel, tail_wheel)
    return _sub(body, _union(cockpit, door)) * 0.90


def sym_us_casevac(x: float, y: float) -> float:
    """Black Hawk silhouette positioned slightly higher for crisp MEDEVAC red cross badge."""
    # Scale & shift Black Hawk upward slightly so roundel sits boldly underneath
    sx = 0.5 + (x - 0.5) / 0.88
    sy = 0.41 + (y - 0.41) / 0.88 + 0.06
    return sym_us_blackhawk(sx, sy) * 0.88


def sym_us_apache(x: float, y: float) -> float:
    """Aggressive front-on AH-64 Apache gunship silhouette (stub wings, radar dome, 30mm)."""
    # Wide main rotor span + Longbow mast radar dome
    rotor = sd_box(x, y, 0.500, 0.340, 0.325, 0.014, 0.006)
    dome = sd_ellipse(x, y, 0.500, 0.312, 0.068, 0.030)
    mast = sd_box(x, y, 0.500, 0.382, 0.022, 0.036, 0.005)
    # Narrow armored tandem fuselage + TADS sensor nose
    fuse = sd_poly(x, y, [
        (0.422, 0.410),
        (0.578, 0.410),
        (0.592, 0.515),
        (0.548, 0.588),
        (0.452, 0.588),
        (0.408, 0.515),
    ]) - 0.010
    # Side engine nacelles flanking upper fuselage
    nac_l = sd_box(x, y, 0.398, 0.440, 0.042, 0.036, 0.014)
    nac_r = sd_box(x, y, 0.602, 0.440, 0.042, 0.036, 0.014)
    # Wide aggressive stub wings angled slightly downward
    wing_l = sd_poly(x, y, [(0.42, 0.482), (0.205, 0.520), (0.205, 0.558), (0.42, 0.532)]) - 0.006
    wing_r = sd_poly(x, y, [(0.58, 0.482), (0.795, 0.520), (0.795, 0.558), (0.58, 0.532)]) - 0.006
    # Hellfire & Hydra ordnance pods under both stub wings
    pods = _union(
        sd_box(x, y, 0.245, 0.572, 0.026, 0.038, 0.010),
        sd_box(x, y, 0.335, 0.562, 0.028, 0.034, 0.010),
        sd_box(x, y, 0.665, 0.562, 0.028, 0.034, 0.010),
        sd_box(x, y, 0.755, 0.572, 0.026, 0.038, 0.010),
    )
    # Landing wheels & struts
    strut_l = sd_segment(x, y, 0.435, 0.572, 0.388, 0.640, 0.011)
    strut_r = sd_segment(x, y, 0.565, 0.572, 0.612, 0.640, 0.011)
    wheel_l = sd_box(x, y, 0.382, 0.645, 0.022, 0.030, 0.010)
    wheel_r = sd_box(x, y, 0.618, 0.645, 0.022, 0.030, 0.010)
    # Underslung 30mm M230 chain gun
    gun_pod = sd_box(x, y, 0.500, 0.610, 0.024, 0.020, 0.008)
    gun_bar = sd_segment(x, y, 0.500, 0.625, 0.500, 0.688, 0.011)

    # Armored canopy visor cutout
    canopy = sd_ellipse(x, y, 0.500, 0.470, 0.056, 0.030)
    intake_l = sd_circle(x, y, 0.398, 0.440, 0.014)
    intake_r = sd_circle(x, y, 0.602, 0.440, 0.014)

    body = _union(rotor, dome, mast, fuse, nac_l, nac_r, wing_l, wing_r, pods, strut_l, strut_r, wheel_l, wheel_r, gun_pod, gun_bar)
    return _sub(body, _union(canopy, intake_l, intake_r))


def sym_opfor_infantry(x: float, y: float) -> float:
    """Crossed AK-47 assault rifle (curved banana mag) and RPG-7 launcher."""
    # Scale comfortably inside the diamond crest
    x = 0.50 + (x - 0.50) / 0.85
    y = 0.475 + (y - 0.475) / 0.85
    # AK-47 angled from bottom-left to top-right
    ax, ay = _rot_pt(x, y, 0.50, 0.48, 0.72)
    ak_stock = sd_poly(ax, ay, [(0.26, 0.468), (0.35, 0.470), (0.35, 0.495), (0.255, 0.528)])
    ak_recv = sd_box(ax, ay, 0.435, 0.478, 0.088, 0.023, 0.006)
    ak_hg = sd_box(ax, ay, 0.575, 0.475, 0.058, 0.019, 0.006)
    ak_barrel = sd_segment(ax, ay, 0.630, 0.474, 0.768, 0.474, 0.011)
    ak_gas = sd_segment(ax, ay, 0.595, 0.456, 0.675, 0.456, 0.008)
    ak_sight = sd_poly(ax, ay, [(0.715, 0.472), (0.730, 0.436), (0.744, 0.472)])
    ak_grip = sd_rot_box(ax, ay, 0.375, 0.522, 0.013, 0.032, -0.32, 0.005)
    # Pronounced unmistakable curved AK banana magazine
    ak_mag = _union(
        sd_rot_box(ax, ay, 0.502, 0.530, 0.020, 0.040, -0.22, 0.007),
        sd_rot_box(ax, ay, 0.535, 0.590, 0.019, 0.040, -0.62, 0.007),
    )
    ak = _union(ak_stock, ak_recv, ak_hg, ak_barrel, ak_gas, ak_sight, ak_grip, ak_mag)

    # RPG-7 angled from bottom-right to top-left
    rx, ry = _rot_pt(x, y, 0.50, 0.48, -0.72)
    rpg_tube = sd_segment(rx, ry, 0.305, 0.480, 0.725, 0.480, 0.016)
    rpg_cone = sd_poly(rx, ry, [(0.692, 0.464), (0.768, 0.438), (0.768, 0.522), (0.692, 0.496)]) - 0.004
    rpg_shield = sd_box(rx, ry, 0.515, 0.480, 0.068, 0.025, 0.008)
    rpg_grip1 = sd_box(rx, ry, 0.455, 0.520, 0.012, 0.028, 0.005)
    rpg_grip2 = sd_box(rx, ry, 0.555, 0.518, 0.012, 0.025, 0.005)
    # Sharp bulbous PG-7 warhead at left muzzle
    rpg_head = sd_poly(rx, ry, [
        (0.208, 0.480),
        (0.272, 0.434),
        (0.328, 0.462),
        (0.328, 0.498),
        (0.272, 0.526),
    ]) - 0.005
    rpg = _union(rpg_tube, rpg_cone, rpg_shield, rpg_grip1, rpg_grip2, rpg_head)

    return _union(ak, rpg) * 0.85


def sym_opfor_armor(x: float, y: float) -> float:
    """Soviet-bloc armored vehicle / T-series tank facing LEFT (rounded dome turret)."""
    # Slight scale-in for diamond margin
    x = 0.50 + (x - 0.50) / 0.90
    y = 0.48 + (y - 0.48) / 0.90
    mx = 1.0 - x
    gun = sd_segment(mx, y, 0.525, 0.430, 0.798, 0.430, 0.016)
    bore_evac = sd_box(mx, y, 0.675, 0.430, 0.032, 0.023, 0.007)
    # Distinct rounded hemispherical cast turret (Soviet dome)
    dome = sd_ellipse(mx, y, 0.435, 0.478, 0.165, 0.096)
    dome_cut = sd_box(mx, y, 0.435, 0.560, 0.22, 0.082, 0.0)
    turret = _sub(dome, dome_cut)
    cupola = sd_box(mx, y, 0.455, 0.376, 0.034, 0.018, 0.008)
    fuel_drum = sd_box(mx, y, 0.232, 0.458, 0.030, 0.022, 0.010)
    hull = sd_poly(mx, y, [
        (0.205, 0.560),
        (0.225, 0.486),
        (0.625, 0.486),
        (0.735, 0.535),
        (0.700, 0.578),
        (0.225, 0.578),
    ]) - 0.007
    track = sd_box(mx, y, 0.460, 0.598, 0.258, 0.060, 0.056)
    wheels = 999.0
    for wx in (0.285, 0.372, 0.460, 0.548, 0.635):
        wheels = min(wheels, sd_circle(mx, y, wx, 0.600, 0.028))
    seam = sd_box(mx, y, 0.435, 0.486, 0.18, 0.009, 0.002)
    body = _union(gun, bore_evac, turret, cupola, fuel_drum, hull, track)
    body = _sub(body, seam)
    return _sub(body, wheels) * 0.90


def sym_opfor_dshk(x: float, y: float) -> float:
    """Tripod-mounted DShK 12.7mm heavy AA machine gun aimed upper-left."""
    x = 0.50 + (x - 0.50) / 0.88
    y = 0.49 + (y - 0.49) / 0.88
    # Tall splayed AA tripod
    hub_x, hub_y = 0.525, 0.520
    leg_l = sd_segment(x, y, hub_x, hub_y, 0.375, 0.678, 0.017)
    leg_r = sd_segment(x, y, hub_x, hub_y, 0.672, 0.678, 0.017)
    leg_m = sd_segment(x, y, hub_x, hub_y, 0.525, 0.648, 0.014)
    cradle = sd_box(x, y, hub_x, hub_y - 0.020, 0.030, 0.028, 0.007)
    # Receiver & heavy barrel elevated ~22 deg pointing upper-left
    dx, dy = -0.927, -0.375
    nx, ny = 0.375, -0.927  # perpendicular pointing UP-right!
    piv = (0.525, 0.468)
    recv_a = (piv[0] - dx * 0.125, piv[1] - dy * 0.125)
    recv_b = (piv[0] + dx * 0.085, piv[1] + dy * 0.085)
    recv = sd_segment(x, y, recv_a[0], recv_a[1], recv_b[0], recv_b[1], 0.030)
    muzzle = (piv[0] + dx * 0.275, piv[1] + dy * 0.275)
    barrel = sd_segment(x, y, recv_b[0], recv_b[1], muzzle[0], muzzle[1], 0.014)
    # Prominent T-slot DShK muzzle brake
    brake = sd_segment(
        x, y,
        muzzle[0] - nx * 0.028, muzzle[1] - ny * 0.028,
        muzzle[0] + nx * 0.028, muzzle[1] + ny * 0.028,
        0.013,
    )
    # Spade grip backplate
    grips = sd_segment(
        x, y,
        recv_a[0] - nx * 0.044, recv_a[1] - ny * 0.044,
        recv_a[0] + nx * 0.044, recv_a[1] + ny * 0.044,
        0.012,
    )
    # Distinct hanging ammo drum/box on lower side of receiver
    ammo_cx = piv[0] - nx * 0.058 + dx * 0.02
    ammo_cy = piv[1] - ny * 0.058 + dy * 0.02
    ammo = sd_rot_box(x, y, ammo_cx, ammo_cy, 0.040, 0.032, 0.38, 0.005)
    ammo_gap = sd_rot_box(x, y, ammo_cx + nx * 0.024, ammo_cy + ny * 0.024, 0.038, 0.007, 0.38, 0.002)
    # Prominent spider-web AA ring sight clearly elevated above receiver
    ring_c = (piv[0] + dx * 0.04 + nx * 0.098, piv[1] + dy * 0.04 + ny * 0.098)
    aa_ring = sd_ring(x, y, ring_c[0], ring_c[1], 0.044, 0.010)
    aa_cross = _inter(
        sd_circle(x, y, ring_c[0], ring_c[1], 0.042),
        min(sd_box(x, y, ring_c[0], ring_c[1], 0.042, 0.006), sd_box(x, y, ring_c[0], ring_c[1], 0.006, 0.042)),
    )
    aa_stem = sd_segment(x, y, piv[0] + dx * 0.04 + nx * 0.025, piv[1] + dy * 0.04 + ny * 0.025,
                         ring_c[0] - nx * 0.036, ring_c[1] - ny * 0.036, 0.009)

    gun_all = _union(leg_l, leg_r, leg_m, cradle, recv, barrel, brake, grips, aa_ring, aa_cross, aa_stem)
    return _union(gun_all, _sub(ammo, ammo_gap)) * 0.88


def sym_opfor_technical(x: float, y: float) -> float:
    """Pickup truck facing LEFT with pedestal-mounted DShK machine gun in open rear bed."""
    x = 0.50 + (x - 0.50) / 0.86
    y = 0.49 + (y - 0.49) / 0.86
    mx = 1.0 - x
    cab = sd_poly(mx, y, [
        (0.245, 0.578),
        (0.245, 0.505),
        (0.495, 0.505),
        (0.505, 0.432),
        (0.628, 0.432),
        (0.668, 0.498),
        (0.758, 0.512),
        (0.768, 0.578),
    ]) - 0.007
    bumper = sd_box(mx, y, 0.770, 0.568, 0.016, 0.018, 0.005)
    pedestal = sd_segment(mx, y, 0.365, 0.505, 0.365, 0.388, 0.016)
    dshk_recv = sd_segment(mx, y, 0.315, 0.402, 0.415, 0.366, 0.025)
    dshk_barrel = sd_segment(mx, y, 0.415, 0.366, 0.575, 0.308, 0.013)
    dshk_brake = sd_rot_box(mx, y, 0.577, 0.306, 0.013, 0.026, -0.35, 0.004)
    dshk_shield = sd_rot_box(mx, y, 0.418, 0.365, 0.012, 0.032, -0.35, 0.004)
    win = sd_poly(mx, y, [(0.525, 0.450), (0.614, 0.450), (0.646, 0.498), (0.525, 0.498)])
    well_r = sd_circle(mx, y, 0.350, 0.585, 0.088)
    well_f = sd_circle(mx, y, 0.675, 0.585, 0.088)

    body = _union(cab, bumper, pedestal, dshk_recv, dshk_barrel, dshk_brake, dshk_shield)
    body = _sub(body, _union(win, well_r, well_f))

    tires = _union(sd_circle(mx, y, 0.350, 0.592, 0.070), sd_circle(mx, y, 0.675, 0.592, 0.070))
    hubs = _union(sd_circle(mx, y, 0.350, 0.592, 0.026), sd_circle(mx, y, 0.675, 0.592, 0.026))
    return _union(body, _sub(tires, hubs)) * 0.86


def sym_us_sniper_team(x: float, y: float) -> float:
    """Crisp centered mil-dot tactical sniper scope reticle cleanly framed inside US shield."""
    cy = 0.51
    ring = abs(sd_circle(x, y, 0.50, cy, 0.175)) - 0.020
    tick_t = sd_segment(x, y, 0.50, cy - 0.235, 0.50, cy - 0.095, 0.017)
    tick_b = sd_segment(x, y, 0.50, cy + 0.095, 0.50, cy + 0.235, 0.017)
    tick_l = sd_segment(x, y, 0.265, cy, 0.405, cy, 0.017)
    tick_r = sd_segment(x, y, 0.595, cy, 0.735, cy, 0.017)
    dot = sd_circle(x, y, 0.50, cy, 0.028)
    return _union(ring, tick_t, tick_b, tick_l, tick_r, dot)


def sym_opfor_sniper_team(x: float, y: float) -> float:
    """Bold PSO-1 Dragunov chevron reticle cleanly centered inside OPFOR diamond."""
    cy = 0.51
    ring = abs(sd_circle(x, y, 0.50, cy, 0.165)) - 0.020
    tick_l = sd_segment(x, y, 0.275, cy, 0.405, cy, 0.017)
    tick_r = sd_segment(x, y, 0.595, cy, 0.725, cy, 0.017)
    tick_b = sd_segment(x, y, 0.50, cy + 0.085, 0.50, cy + 0.220, 0.017)
    chev_l = sd_segment(x, y, 0.445, cy + 0.042, 0.50, cy - 0.018, 0.018)
    chev_r = sd_segment(x, y, 0.555, cy + 0.042, 0.50, cy - 0.018, 0.018)
    return _union(ring, tick_l, tick_r, tick_b, chev_l, chev_r)


# =============================================================================
# Badge Renderer (Multi-layered metallic bevel, shadow, crest, icon)
# =============================================================================

ICON_SPECS: List[Tuple[str, str, Callable[[float, float], float]]] = [
    ("US_Infantry", "US", sym_us_infantry),
    ("US_SniperTeam", "US", sym_us_sniper_team),
    ("US_Armor", "US", sym_us_armor),
    ("US_Humvee", "US", sym_us_humvee),
    ("US_Mortar", "US", sym_us_mortar),
    ("US_BlackHawk", "US", sym_us_blackhawk),
    ("US_Casevac", "US_MED", sym_us_casevac),
    ("US_Apache", "US", sym_us_apache),
    ("OPFOR_Infantry", "OPFOR", sym_opfor_infantry),
    ("OPFOR_SniperTeam", "OPFOR", sym_opfor_sniper_team),
    ("OPFOR_Armor", "OPFOR", sym_opfor_armor),
    ("OPFOR_DShK", "OPFOR", sym_opfor_dshk),
    ("OPFOR_Technical", "OPFOR", sym_opfor_technical),
]


def render_icon(kind: str, sym_fn: Callable[[float, float], float], size: int = SIZE) -> bytearray:
    """Render a crisp 256x256 straight-RGBA badge texture."""
    out = bytearray(size * size * 4)
    aa = 1.6 / size
    is_opfor = (kind == "OPFOR")
    is_med = (kind == "US_MED")

    # Palette
    if is_opfor:
        keyline = _hex("#180606")
        rim_top = _hex("#FF6456")
        rim_bot = _hex("#B81815")
        fill_top = _hex("#3A1114")
        fill_bot = _hex("#160608")
        sym_top = _hex("#FFFFFF")
        sym_bot = _hex("#FFD4D0")
        pip_col = _hex("#FF7668")
        spec_col = _hex("#FFB4AC")
    elif is_med:
        keyline = _hex("#07121A")
        rim_top = _hex("#A8F4FF")
        rim_bot = _hex("#2E96E6")
        fill_top = _hex("#14344D")
        fill_bot = _hex("#081726")
        sym_top = _hex("#FFFFFF")
        sym_bot = _hex("#E2F6FF")
        pip_col = _hex("#FFFFFF")
        spec_col = _hex("#D8FAFF")
    else:
        keyline = _hex("#071018")
        rim_top = _hex("#62C4FF")
        rim_bot = _hex("#1E6EC4")
        fill_top = _hex("#152D4A")
        fill_bot = _hex("#081422")
        sym_top = _hex("#FFFFFF")
        sym_bot = _hex("#D6ECFF")
        pip_col = _hex("#82D2FF")
        spec_col = _hex("#B8E6FF")

    frame_fn = sd_opfor_frame if is_opfor else sd_us_frame
    idx = 0
    for py in range(size):
        y = (py + 0.5) / size
        t_y = _clamp01((y - 0.08) / 0.84)
        for px in range(size):
            x = (px + 0.5) / size
            d_frame = frame_fn(x, y)
            d_shadow = frame_fn(x, y - 0.022)

            # Start transparent (pre-seed rgb with keyline color so filtering never halos)
            col: RGBA = (keyline[0], keyline[1], keyline[2], 0.0)

            # 1. Soft dark outer drop-shadow halo for strong pop on sunlit sand & dark slate
            if d_shadow < 0.065:
                sh_a = (1.0 - _smoothstep(-0.010, 0.056, d_shadow)) * 0.58
                col = _over(col, (0.02, 0.03, 0.05, sh_a))

            if d_frame < 0.045:
                # 2. Crisp dark outer keyline border
                key_a = _cov(d_frame - 0.030, aa)
                if key_a > 0.0:
                    col = _over(col, (keyline[0], keyline[1], keyline[2], key_a))

                # 3. Metallic gradient bevel border
                rim_a = _cov(d_frame, aa)
                if rim_a > 0.0:
                    # Slight diagonal light bias toward top-left
                    rim_t = _clamp01(t_y * 0.85 + (x - 0.2) * 0.20)
                    rim_c = _lerp_rgb(rim_top, rim_bot, rim_t)
                    col = _over(col, (rim_c[0], rim_c[1], rim_c[2], rim_a))

                # 4. Inner dark gradient fill face
                d_inner = d_frame + 0.042
                fill_a = _cov(d_inner, aa)
                if fill_a > 0.0:
                    f_c = _lerp_rgb(fill_top, fill_bot, t_y)
                    # Subtle top-center tactical spotlight sheen
                    dx_s = (x - 0.50) * 1.4
                    dy_s = (y - 0.26) * 2.0
                    glow = math.exp(-(dx_s * dx_s + dy_s * dy_s) * 2.4) * 0.16
                    f_c = (
                        min(1.0, f_c[0] + glow * rim_top[0]),
                        min(1.0, f_c[1] + glow * rim_top[1]),
                        min(1.0, f_c[2] + glow * rim_top[2]),
                    )
                    col = _over(col, (f_c[0], f_c[1], f_c[2], fill_a))

                    # 5. Crisp inner top specular bevel line
                    d_spec = abs(d_inner + 0.010) - 0.007
                    spec_a = _cov(d_spec, aa) * fill_a * _clamp01((0.52 - y) * 3.5) * 0.55
                    if spec_a > 0.0:
                        col = _over(col, (spec_col[0], spec_col[1], spec_col[2], spec_a))

                    # 6. Faction header crest pip (US 5-point star / OPFOR hostile chevron)
                    if is_opfor:
                        d_pip = sd_poly(x, y, [
                            (0.50, 0.145), (0.562, 0.215), (0.535, 0.228),
                            (0.50, 0.188), (0.465, 0.228), (0.438, 0.215),
                        ])
                        pip_a = _cov(d_pip, aa) * fill_a
                        if pip_a > 0.0:
                            col = _over(col, (pip_col[0], pip_col[1], pip_col[2], pip_a))
                    else:
                        d_pip = sd_star5(x, y, 0.50, 0.196, 0.056, 0.023)
                        pip_a = _cov(d_pip, aa) * fill_a
                        if pip_a > 0.0:
                            col = _over(col, (pip_col[0], pip_col[1], pip_col[2], pip_a))

                    # 7. Interior drop shadow behind unit silhouette
                    d_sym = sym_fn(x, y)
                    d_sym_sh = sym_fn(x, y - 0.020)
                    sh_sym_a = _cov(d_sym_sh - 0.008, aa * 2.2) * fill_a * 0.62
                    if sh_sym_a > 0.0:
                        col = _over(col, (0.01, 0.02, 0.03, sh_sym_a))

                    # 8. Bold high-contrast graphic silhouette
                    sym_a = _cov(d_sym, aa) * fill_a
                    if sym_a > 0.0:
                        s_t = _clamp01((y - 0.30) / 0.38)
                        s_c = _lerp_rgb(sym_top, sym_bot, s_t)
                        col = _over(col, (s_c[0], s_c[1], s_c[2], sym_a))

                    # 9. CASEVAC white roundel + vivid red medical cross badge
                    if is_med:
                        d_med_sh = sd_circle(x, y, 0.50, 0.665, 0.118)
                        col = _over(col, (0.02, 0.03, 0.06, _cov(d_med_sh - 0.012, aa * 1.8) * fill_a * 0.65))
                        d_med_ring = sd_circle(x, y, 0.50, 0.665, 0.112)
                        mr_a = _cov(d_med_ring, aa) * fill_a
                        if mr_a > 0.0:
                            col = _over(col, (1.0, 1.0, 1.0, mr_a))
                        d_cross = sd_cross(x, y, 0.50, 0.665, 0.074, 0.028, 0.005)
                        cr_a = _cov(d_cross, aa) * fill_a
                        if cr_a > 0.0:
                            col = _over(col, (0.90, 0.12, 0.12, cr_a))

            out[idx] = max(0, min(255, int(col[0] * 255.0 + 0.5)))
            out[idx + 1] = max(0, min(255, int(col[1] * 255.0 + 0.5)))
            out[idx + 2] = max(0, min(255, int(col[2] * 255.0 + 0.5)))
            out[idx + 3] = max(0, min(255, int(col[3] * 255.0 + 0.5)))
            idx += 4
    return out


# =============================================================================
# Visual Verification Preview Sheet (100% + 36px on dark & sunlit desert sand)
# =============================================================================

def _downsample_rgba(src: bytes, src_size: int, dst_size: int) -> bytes:
    """Premultiplied box-filter downsample for faithful gameplay-scale preview."""
    dst = bytearray(dst_size * dst_size * 4)
    scale = src_size / dst_size
    for dy in range(dst_size):
        y0 = int(dy * scale)
        y1 = min(src_size, max(y0 + 1, int(math.ceil((dy + 1) * scale))))
        for dx in range(dst_size):
            x0 = int(dx * scale)
            x1 = min(src_size, max(x0 + 1, int(math.ceil((dx + 1) * scale))))
            sr = sg = sb = sa = 0.0
            cnt = 0.0
            for sy in range(y0, y1):
                row_off = sy * src_size * 4
                for sx in range(x0, x1):
                    i = row_off + sx * 4
                    a = src[i + 3] / 255.0
                    sr += (src[i] / 255.0) * a
                    sg += (src[i + 1] / 255.0) * a
                    sb += (src[i + 2] / 255.0) * a
                    sa += a
                    cnt += 1.0
            oa = sa / cnt
            oi = (dy * dst_size + dx) * 4
            if sa > 1e-6:
                dst[oi] = max(0, min(255, int((sr / sa) * 255.0 + 0.5)))
                dst[oi + 1] = max(0, min(255, int((sg / sa) * 255.0 + 0.5)))
                dst[oi + 2] = max(0, min(255, int((sb / sa) * 255.0 + 0.5)))
                dst[oi + 3] = max(0, min(255, int(oa * 255.0 + 0.5)))
    return bytes(dst)


def _blit_over(canvas: bytearray, cw: int, ch: int, img: bytes, iw: int, ih: int, ox: int, oy: int) -> None:
    for y in range(ih):
        cy = oy + y
        if cy < 0 or cy >= ch:
            continue
        for x in range(iw):
            cx = ox + x
            if cx < 0 or cx >= cw:
                continue
            si = (y * iw + x) * 4
            sa = img[si + 3] / 255.0
            if sa <= 0.0:
                continue
            di = (cy * cw + cx) * 4
            inv = 1.0 - sa
            canvas[di] = max(0, min(255, int(img[si] * sa + canvas[di] * inv + 0.5)))
            canvas[di + 1] = max(0, min(255, int(img[si + 1] * sa + canvas[di + 1] * inv + 0.5)))
            canvas[di + 2] = max(0, min(255, int(img[si + 2] * sa + canvas[di + 2] * inv + 0.5)))
            canvas[di + 3] = 255


def _fill_rect(canvas: bytearray, cw: int, ch: int, x0: int, y0: int, x1: int, y1: int, rgb: Tuple[int, int, int]) -> None:
    r, g, b = rgb
    for y in range(max(0, y0), min(ch, y1)):
        row = y * cw * 4
        for x in range(max(0, x0), min(cw, x1)):
            i = row + x * 4
            canvas[i] = r
            canvas[i + 1] = g
            canvas[i + 2] = b
            canvas[i + 3] = 255


def build_preview_sheet(rendered: List[Tuple[str, bytes]], out_path: Path) -> None:
    """Create a 2-background inspection sheet: large 160px + gameplay 36px rows."""
    n_us = sum(1 for name, _ in rendered if name.startswith("US_"))
    n_op = len(rendered) - n_us
    cols = max(n_us, n_op)
    cell = 176
    pad = 16
    small = 36
    w = pad + cols * (cell + pad)
    h = pad + cell + pad + cell + pad + (small + 28) * 2 + pad
    canvas = bytearray(w * h * 4)
    _fill_rect(canvas, w, h, 0, 0, w, h, (26, 33, 38))

    # Row 1: US icons on dark slate
    y_us = pad
    col_i = 0
    for name, data in rendered:
        if not name.startswith("US_"):
            continue
        x = pad + col_i * (cell + pad)
        _fill_rect(canvas, w, h, x, y_us, x + cell, y_us + cell, (38, 48, 54))
        thumb = _downsample_rgba(data, SIZE, 160)
        _blit_over(canvas, w, h, thumb, 160, 160, x + 8, y_us + 8)
        col_i += 1

    # Row 2: OPFOR icons on sunlit Afghan desert sand
    y_op = pad + cell + pad
    col_i = 0
    for name, data in rendered:
        if not name.startswith("OPFOR_"):
            continue
        x = pad + col_i * (cell + pad)
        _fill_rect(canvas, w, h, x, y_op, x + cell, y_op + cell, (176, 152, 114))
        thumb = _downsample_rgba(data, SIZE, 160)
        _blit_over(canvas, w, h, thumb, 160, 160, x + 8, y_op + 8)
        col_i += 1

    # Row 3: ALL 11 icons at 36x36 gameplay scale on dark slate background
    y_s1 = y_op + cell + pad
    _fill_rect(canvas, w, h, pad, y_s1, w - pad, y_s1 + small + 20, (34, 42, 46))
    step_s = (w - pad * 4) // len(rendered)
    for i, (_, data) in enumerate(rendered):
        sm = _downsample_rgba(data, SIZE, small)
        _blit_over(canvas, w, h, sm, small, small, pad * 2 + i * step_s + 24, y_s1 + 10)

    # Row 4: ALL 11 icons at 36x36 gameplay scale on sunlit desert-sand background
    y_s2 = y_s1 + small + 28
    _fill_rect(canvas, w, h, pad, y_s2, w - pad, y_s2 + small + 20, (176, 152, 114))
    for i, (_, data) in enumerate(rendered):
        sm = _downsample_rgba(data, SIZE, small)
        _blit_over(canvas, w, h, sm, small, small, pad * 2 + i * step_s + 24, y_s2 + 10)

    _write_png_rgba(out_path, w, h, bytes(canvas))


def generate_all(staging: Path) -> List[Tuple[str, Path]]:
    staging.mkdir(parents=True, exist_ok=True)
    rendered: List[Tuple[str, bytes]] = []
    paths: List[Tuple[str, Path]] = []
    for key, kind, sym_fn in ICON_SPECS:
        data = bytes(render_icon(kind, sym_fn, SIZE))
        png_path = staging / f"T_Icon_{key}.png"
        _write_png_rgba(png_path, SIZE, SIZE, data)
        rendered.append((key, data))
        paths.append((key, png_path))
        print(f"GENERATED {png_path.name} ({len(data)} RGBA bytes)")
    preview_path = staging / "icon_sheet_preview.png"
    build_preview_sheet(rendered, preview_path)
    print(f"PREVIEW {preview_path}")
    return paths


def import_into_unreal(paths: List[Tuple[str, Path]]) -> None:
    import unreal

    editor = unreal.EditorAssetLibrary
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    if not editor.does_directory_exist(DEST_DIR):
        editor.make_directory(DEST_DIR)

    for key, png_path in paths:
        asset_name = f"T_Icon_{key}"
        task = unreal.AssetImportTask()
        task.filename = str(png_path)
        task.destination_path = DEST_DIR
        task.destination_name = asset_name
        task.automated = True
        task.replace_existing = True
        task.save = True
        tools.import_asset_tasks([task])

        tex = editor.load_asset(f"{DEST_DIR}/{asset_name}")
        if not tex:
            raise RuntimeError(f"Failed to import UI icon texture {asset_name}")
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("never_stream", True)
        tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
        tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
        editor.save_loaded_asset(tex, False)
        unreal.log(f"UNIT_ICON_IMPORTED {tex.get_path_name()}")


def main() -> None:
    try:
        import unreal  # noqa: F401
        root = Path(unreal.Paths.project_dir()).resolve()
        in_ue = True
    except ImportError:
        root = Path(__file__).resolve().parent.parent
        in_ue = False

    staging = root / SUB_DIR
    paths = generate_all(staging)
    if in_ue:
        import_into_unreal(paths)


if __name__ == "__main__":
    main()
