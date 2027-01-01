"""Generate military-themed bottom HUD button plates, panel chassis, and tactical command icons
for ModernCombatRTS, plus a contact-sheet preview, and import them into UE5 (/Game/Riverfront/UI/Theme/).

Design language: Modern NATO tactical console (brushed olive-gunmetal armor plates, 45-degree
chamfered metallic bevels, recessed inner bezels, corner rivets/ticks, LED status indicators,
and high-contrast supersampled military silhouettes).

Run standalone (generates PNGs + preview contact sheet):
  Intermediate/RiverfrontMortarSound/env/Scripts/python.exe Tools/build_riverfront_hud_theme.py

Import generated PNGs into UE 5.8 (/Game/Riverfront/UI/Theme/):
  C:/Epic/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe ModernCombatRTS.uproject -run=pythonscript -script=Tools/build_riverfront_hud_theme.py -nop4 -nosplash -unattended
"""

from __future__ import annotations

import math
from pathlib import Path
from typing import Callable

DEST_DIR = "/Game/Riverfront/UI/Theme"
SUB_DIR = "Intermediate/RiverfrontSources/HUDTheme"
ICON_SIZE = 128
SS = 4  # 4x supersampling for razor-sharp anti-aliased icons at 18..28 px gameplay scale


def _chamfer_poly(x0: float, y0: float, x1: float, y1: float, c: float) -> list[tuple[float, float]]:
    """Octagonal 45-degree military chamfered rectangle."""
    return [
        (x0 + c, y0), (x1 - c, y0),
        (x1, y0 + c), (x1, y1 - c),
        (x1 - c, y1), (x0 + c, y1),
        (x0, y1 - c), (x0, y0 + c),
    ]


def _render_plate(
    w: int,
    h: int,
    chamfer: int,
    top_rgb: tuple[int, int, int],
    bot_rgb: tuple[int, int, int],
    border_outer: tuple[int, int, int, int],
    border_top_hl: tuple[int, int, int, int],
    border_bot_sh: tuple[int, int, int, int],
    inner_bevel: tuple[int, int, int, int],
    alpha_fill: int = 246,
    *,
    rivets: bool = False,
    knurl_left: bool = False,
    hatch_disabled: bool = False,
    top_ticks: bool = False,
    glow_rgb: tuple[int, int, int] | None = None,
    glow_strength: float = 0.0,
    seed: int = 42,
):
    import numpy as np
    from PIL import Image, ImageDraw

    rng = np.random.default_rng(seed)

    # 1. Base vertical brushed-metal gradient with fine horizontal micro-grain
    y_t = np.linspace(0.0, 1.0, h, dtype=np.float32)[:, None]
    x_t = np.linspace(0.0, 1.0, w, dtype=np.float32)[None, :]
    grad = np.zeros((h, w, 4), dtype=np.float32)
    for ch in range(3):
        grad[:, :, ch] = top_rgb[ch] * (1.0 - y_t) + bot_rgb[ch] * y_t
    grad[:, :, 3] = float(alpha_fill)

    # Subtle brushed-steel horizontal streaks + micro-noise (keeps plates tactile, never flat plastic)
    row_grain = rng.normal(0.0, 3.2, size=(h, 1)).astype(np.float32)
    pix_grain = rng.normal(0.0, 1.6, size=(h, w)).astype(np.float32)
    # Soft vignette toward left/right edges for curved armor-plate depth
    edge_shade = -10.0 * ((x_t - 0.5) * 2.0) ** 4
    delta = row_grain + pix_grain + edge_shade
    for ch in range(3):
        grad[:, :, ch] = np.clip(grad[:, :, ch] + delta, 0.0, 255.0)

    # Optional recessed tactical inner glow (hover/active)
    if glow_rgb is not None and glow_strength > 0.0:
        cx = (x_t - 0.5) * 2.0
        cy = (y_t - 0.35) * 2.0
        radial = np.clip(1.0 - np.sqrt(cx * cx * 0.55 + cy * cy * 0.85), 0.0, 1.0) ** 1.6
        for ch in range(3):
            grad[:, :, ch] = np.clip(grad[:, :, ch] + glow_rgb[ch] * radial * glow_strength, 0.0, 255.0)

    # Optional disabled diagonal tactical hatching
    if hatch_disabled:
        yy, xx = np.mgrid[0:h, 0:w]
        stripe = (((xx + yy) % 10) < 3).astype(np.float32)
        for ch in range(3):
            grad[:, :, ch] = np.clip(grad[:, :, ch] - stripe * 9.0, 0.0, 255.0)

    img = Image.fromarray(grad.astype(np.uint8), mode="RGBA")

    # 2. Chamfered alpha mask (supersampled 2x for crisp 45-deg corners)
    m_ss = Image.new("L", (w * 2, h * 2), 0)
    md = ImageDraw.Draw(m_ss)
    md.polygon(_chamfer_poly(2, 2, w * 2 - 3, h * 2 - 3, chamfer * 2), fill=255)
    mask = m_ss.resize((w, h), Image.Resampling.LANCZOS)
    img.putalpha(Image.fromarray((np.array(mask, dtype=np.float32) * (alpha_fill / 255.0)).astype(np.uint8)))

    # 3. Crisp layered military bevels, recessed inner rim, knurling, ticks, and corner rivets
    overlay = Image.new("RGBA", (w * 2, h * 2), (0, 0, 0, 0))
    od = ImageDraw.Draw(overlay)
    c2 = chamfer * 2
    W, H = w * 2 - 1, h * 2 - 1

    # Outer dark armor rim
    outer_pts = _chamfer_poly(2, 2, W - 2, H - 2, c2)
    od.polygon(outer_pts, outline=border_outer, width=3)

    # Inner recessed frame
    in_pts = _chamfer_poly(8, 8, W - 8, H - 8, max(4, c2 - 4))
    od.polygon(in_pts, outline=inner_bevel, width=2)

    # Directional metallic bevel: bright top + top-left chamfer, dark bottom + bottom-right
    od.line([(2 + c2, 5), (W - 2 - c2, 5)], fill=border_top_hl, width=3)
    od.line([(5, 2 + c2), (2 + c2, 5)], fill=border_top_hl, width=3)
    od.line([(W - 2 - c2, 5), (W - 5, 2 + c2)], fill=border_top_hl, width=2)
    od.line([(5, 2 + c2), (5, H - 2 - c2)], fill=(border_top_hl[0], border_top_hl[1], border_top_hl[2], border_top_hl[3] // 2), width=2)

    od.line([(2 + c2, H - 5), (W - 2 - c2, H - 5)], fill=border_bot_sh, width=3)
    od.line([(W - 5, 2 + c2), (W - 5, H - 2 - c2)], fill=border_bot_sh, width=2)
    od.line([(W - 2 - c2, H - 5), (W - 5, H - 2 - c2)], fill=border_bot_sh, width=3)

    # Left-side tactical knurl grip ticks (military radio / weapon switch feel)
    if knurl_left:
        kx0, kx1 = 12, 20
        for ky in range(c2 + 10, H - c2 - 8, 9):
            od.line([(kx0, ky), (kx1, ky)], fill=(175, 198, 190, 48), width=2)
            od.line([(kx0, ky + 3), (kx1, ky + 3)], fill=(8, 12, 12, 110), width=2)

    # Subtle ruler/telemetry ticks along top edge of main console panel
    if top_ticks:
        for tx in range(c2 + 28, W - c2 - 28, 22):
            th = 10 if ((tx // 22) % 4 == 0) else 5
            od.line([(tx, 9), (tx, 9 + th)], fill=(145, 178, 172, 62), width=2)

    # Machined corner hex rivets on panel chassis
    if rivets:
        r_off = max(18, c2 + 8)
        for rx, ry in ((r_off, r_off), (W - r_off, r_off), (r_off, H - r_off), (W - r_off, H - r_off)):
            od.ellipse([rx - 7, ry - 7, rx + 7, ry + 7], fill=(12, 17, 17, 220), outline=(115, 138, 132, 170), width=2)
            od.ellipse([rx - 4, ry - 4, rx + 4, ry + 4], fill=(64, 78, 74, 210))
            od.line([(rx - 3, ry - 1), (rx + 3, ry + 1)], fill=(16, 20, 20, 210), width=2)

    ov_sm = overlay.resize((w, h), Image.Resampling.LANCZOS)
    return Image.alpha_composite(img, ov_sm)


# =============================================================================
# Military Command Icon Drawing Functions (drawn on 512x512 canvas -> downsampled 128x128)
# White + subtle metallic shading so UE5 DrawTexture can tint cleanly per state!
# =============================================================================

FG = (244, 249, 246, 255)
MID = (196, 212, 206, 255)
DIM = (142, 162, 156, 230)
CUT = (0, 0, 0, 0)
DARK = (18, 24, 24, 215)


def _draw_bound(d, s: int) -> None:
    # Twin bold staggered NATO maneuver chevrons (forward bound + rear overwatch cover)
    def bold_arrow(cx: float, cy: float, w: float, h: float, thick: float, col):
        pts = [
            (cx - w, cy + h * 0.45),
            (cx, cy - h * 0.55),
            (cx + w, cy + h * 0.45),
            (cx + w - thick * 0.72, cy + h * 0.45 + thick * 0.58),
            (cx, cy - h * 0.55 + thick * 1.28),
            (cx - w + thick * 0.72, cy + h * 0.45 + thick * 0.58),
        ]
        d.polygon(pts, fill=col)

    # Rear overwatch chevron (bottom-right, muted metallic)
    bold_arrow(s * 0.65, s * 0.62, s * 0.24, s * 0.26, s * 0.11, MID)
    # Lead bounding chevron (upper-left, bright white)
    bold_arrow(s * 0.36, s * 0.34, s * 0.25, s * 0.28, s * 0.115, FG)
    # Tactical leap dots connecting the alternating bounds
    for px, py in ((0.50, 0.52), (0.44, 0.46)):
        d.ellipse([(px - 0.035) * s, (py - 0.035) * s, (px + 0.035) * s, (py + 0.035) * s], fill=DIM)


def _draw_frag(d, s: int) -> None:
    # M67 baseball fragmentation grenade with fuze neck, safety lever (spoon), and pull-ring
    # Body sphere
    d.ellipse([s * 0.22, s * 0.34, s * 0.76, s * 0.88], fill=FG)
    # Subtle tactical band + highlight across grenade body
    d.rectangle([s * 0.23, s * 0.56, s * 0.75, s * 0.65], fill=DARK)
    d.rectangle([s * 0.25, s * 0.585, s * 0.73, s * 0.625], fill=MID)
    # Top fuze assembly
    d.rounded_rectangle([s * 0.40, s * 0.21, s * 0.58, s * 0.37], radius=s * 0.03, fill=FG)
    d.rectangle([s * 0.36, s * 0.16, s * 0.62, s * 0.24], fill=FG)
    # Curved safety spoon on right side
    spoon = [
        (s * 0.58, s * 0.17), (s * 0.73, s * 0.21), (s * 0.83, s * 0.40),
        (s * 0.84, s * 0.62), (s * 0.77, s * 0.63), (s * 0.75, s * 0.42),
        (s * 0.68, s * 0.28), (s * 0.58, s * 0.24),
    ]
    d.polygon(spoon, fill=MID)
    # Pull-ring on left
    d.ellipse([s * 0.18, s * 0.13, s * 0.37, s * 0.32], outline=FG, width=int(s * 0.045))


def _draw_smoke(d, s: int) -> None:
    # M18 cylindrical smoke grenade canister tilted bottom-left + billowing stylized smoke cloud
    # Billowing smoke cloud (overlapping crisp circles)
    for cx, cy, r, col in (
        (0.56, 0.36, 0.17, MID),
        (0.72, 0.42, 0.15, MID),
        (0.46, 0.48, 0.13, FG),
        (0.62, 0.50, 0.16, FG),
        (0.76, 0.55, 0.12, DIM),
        (0.64, 0.25, 0.12, DIM),
    ):
        d.ellipse([(cx - r) * s, (cy - r) * s, (cx + r) * s, (cy + r) * s], fill=col)
    # Canister body (lower left)
    d.rounded_rectangle([s * 0.16, s * 0.48, s * 0.42, s * 0.87], radius=s * 0.05, fill=FG, outline=DARK, width=int(s * 0.025))
    d.rectangle([s * 0.18, s * 0.57, s * 0.40, s * 0.64], fill=DARK)
    d.rounded_rectangle([s * 0.22, s * 0.39, s * 0.36, s * 0.50], radius=s * 0.02, fill=MID)


def _draw_suppress(d, s: int) -> None:
    # Unmistakable cyclic machine-gun salvo: 3 stacked rifle cartridges/tracers streaking right!
    def bullet(y_c: float, x_tail: float, x_tip: float, hh: float, col):
        # Cartridge body + ogive pointed nose
        pts = [
            (x_tail, y_c - hh),
            (x_tip - hh * 2.4, y_c - hh),
            (x_tip - hh * 0.9, y_c - hh * 0.65),
            (x_tip, y_c),
            (x_tip - hh * 0.9, y_c + hh * 0.65),
            (x_tip - hh * 2.4, y_c + hh),
            (x_tail, y_c + hh),
        ]
        d.polygon(pts, fill=col)
        # Extractor groove near tail
        d.rectangle([x_tail + s * 0.045, y_c - hh * 1.05, x_tail + s * 0.075, y_c + hh * 1.05], fill=DARK)

    # Speed streaks on left
    for y_c, x0, x1 in ((0.25, 0.10, 0.34), (0.50, 0.16, 0.44), (0.75, 0.10, 0.34)):
        d.line([(s * x0, s * y_c), (s * x1, s * y_c)], fill=DIM, width=int(s * 0.045))
    # Three staggered high-velocity rounds
    bullet(s * 0.25, s * 0.34, s * 0.80, s * 0.072, MID)
    bullet(s * 0.50, s * 0.44, s * 0.91, s * 0.080, FG)
    bullet(s * 0.75, s * 0.34, s * 0.80, s * 0.072, MID)


def _draw_at4(d, s: int) -> None:
    # Angled M136 AT4 launcher tube (bottom-left to top-right) + flared venturi + warhead chevron
    ang = -math.radians(36)
    ca, sa = math.cos(ang), math.sin(ang)

    def rot(px: float, py: float) -> tuple[float, float]:
        return (s * 0.48 + px * ca - py * sa, s * 0.54 + px * sa + py * ca)

    # Main fiberglass tube
    tube = [rot(-s * 0.32, -s * 0.065), rot(s * 0.24, -s * 0.065), rot(s * 0.24, s * 0.065), rot(-s * 0.32, s * 0.065)]
    d.polygon(tube, fill=FG)
    # Flared rear venturi cone (bottom-left)
    vent = [rot(-s * 0.42, -s * 0.11), rot(-s * 0.30, -s * 0.065), rot(-s * 0.30, s * 0.065), rot(-s * 0.42, s * 0.11)]
    d.polygon(vent, fill=MID)
    # Front bumper ring + yellow band stripe
    ring = [rot(s * 0.20, -s * 0.095), rot(s * 0.28, -s * 0.095), rot(s * 0.28, s * 0.095), rot(s * 0.20, s * 0.095)]
    d.polygon(ring, fill=MID)
    band = [rot(s * 0.05, -s * 0.068), rot(s * 0.13, -s * 0.068), rot(s * 0.13, s * 0.068), rot(s * 0.05, s * 0.068)]
    d.polygon(band, fill=DARK)
    # Sight & shoulder grip
    sight = [rot(-s * 0.08, -s * 0.13), rot(s * 0.02, -s * 0.13), rot(s * 0.02, -s * 0.06), rot(-s * 0.08, -s * 0.06)]
    d.polygon(sight, fill=DIM)
    # Forward HEAT jet chevron
    jet = [rot(s * 0.32, -s * 0.12), rot(s * 0.46, 0.0), rot(s * 0.32, s * 0.12), rot(s * 0.36, 0.0)]
    d.polygon(jet, fill=FG)


def _draw_foxhole(d, s: int) -> None:
    # Angled military E-tool entrenching spade plunging into stacked sandbag parapet
    # Stacked sandbag wall (lower half)
    for row_y, xs, col in (
        (0.68, (0.12, 0.38, 0.64), MID),
        (0.55, (0.23, 0.50), FG),
    ):
        for x0 in xs:
            d.rounded_rectangle(
                [x0 * s, row_y * s, (x0 + 0.24) * s, (row_y + 0.145) * s],
                radius=s * 0.06, fill=col, outline=DARK, width=int(s * 0.028),
            )
    # Angled E-tool spade (top-right handle down into sandbags)
    ang = math.radians(38)
    ca, sa = math.cos(ang), math.sin(ang)

    def rpt(px: float, py: float) -> tuple[float, float]:
        return (s * 0.52 + px * ca - py * sa, s * 0.36 + px * sa + py * ca)

    # Spade pointed blade
    blade = [rpt(-s * 0.09, s * 0.06), rpt(s * 0.09, s * 0.06), rpt(s * 0.08, s * 0.22), rpt(0.0, s * 0.30), rpt(-s * 0.08, s * 0.22)]
    d.polygon(blade, fill=FG, outline=DARK, width=int(s * 0.025))
    # Shaft
    d.line([rpt(0.0, -s * 0.24), rpt(0.0, s * 0.08)], fill=FG, width=int(s * 0.065))
    # D-grip top handle
    grip = [rpt(-s * 0.09, -s * 0.30), rpt(s * 0.09, -s * 0.30), rpt(s * 0.09, -s * 0.22), rpt(-s * 0.09, -s * 0.22)]
    d.polygon(grip, fill=MID)
    # Earth trench floor bar
    d.rounded_rectangle([s * 0.10, s * 0.84, s * 0.90, s * 0.90], radius=s * 0.02, fill=DIM)


def _draw_aid(d, s: int) -> None:
    # Military IFAK cross inside chamfered octagon
    d.polygon(_chamfer_poly(s * 0.14, s * 0.14, s * 0.86, s * 0.86, s * 0.14), fill=DIM, outline=FG, width=int(s * 0.035))
    d.rounded_rectangle([s * 0.41, s * 0.24, s * 0.59, s * 0.76], radius=s * 0.03, fill=FG)
    d.rounded_rectangle([s * 0.24, s * 0.41, s * 0.76, s * 0.59], radius=s * 0.03, fill=FG)


def _draw_fire_maneuver(d, s: int) -> None:
    # Base-of-fire horizontal suppression arrow (bottom) + sweeping curved flank arrow (top)
    # Bottom pin / base of fire
    d.line([(s * 0.14, s * 0.74), (s * 0.68, s * 0.74)], fill=MID, width=int(s * 0.08))
    d.polygon([(s * 0.64, s * 0.61), (s * 0.86, s * 0.74), (s * 0.64, s * 0.87)], fill=MID)
    # Curved flanking arc over top
    d.arc([s * 0.16, s * 0.18, s * 0.82, s * 0.86], start=195, end=330, fill=FG, width=int(s * 0.085))
    d.polygon([(s * 0.68, s * 0.20), (s * 0.88, s * 0.44), (s * 0.60, s * 0.42)], fill=FG)
    # Target pip on right
    d.ellipse([s * 0.74, s * 0.48, s * 0.86, s * 0.60], outline=DIM, width=int(s * 0.035))


def _draw_posture_def(d, s: int) -> None:
    # Armored tactical shield with central fortification bar
    shield = [
        (s * 0.50, s * 0.12), (s * 0.82, s * 0.24),
        (s * 0.78, s * 0.60), (s * 0.50, s * 0.88),
        (s * 0.22, s * 0.60), (s * 0.18, s * 0.24),
    ]
    d.polygon(shield, fill=FG)
    inner = [
        (s * 0.50, s * 0.24), (s * 0.70, s * 0.32),
        (s * 0.67, s * 0.56), (s * 0.50, s * 0.74),
        (s * 0.33, s * 0.56), (s * 0.30, s * 0.32),
    ]
    d.polygon(inner, fill=DARK)
    d.polygon([
        (s * 0.37, s * 0.50), (s * 0.50, s * 0.37), (s * 0.63, s * 0.50),
        (s * 0.58, s * 0.56), (s * 0.50, s * 0.47), (s * 0.42, s * 0.56),
    ], fill=MID)


def _draw_posture_tac(d, s: int) -> None:
    # Balanced tactical reticle + corner brackets
    d.ellipse([s * 0.22, s * 0.22, s * 0.78, s * 0.78], outline=FG, width=int(s * 0.065))
    d.ellipse([s * 0.42, s * 0.42, s * 0.58, s * 0.58], fill=FG)
    w = int(s * 0.065)
    d.line([(s * 0.50, s * 0.10), (s * 0.50, s * 0.30)], fill=MID, width=w)
    d.line([(s * 0.50, s * 0.70), (s * 0.50, s * 0.90)], fill=MID, width=w)
    d.line([(s * 0.10, s * 0.50), (s * 0.30, s * 0.50)], fill=MID, width=w)
    d.line([(s * 0.70, s * 0.50), (s * 0.90, s * 0.50)], fill=MID, width=w)


def _draw_posture_stealth(d, s: int) -> None:
    # Recon optics eye + low-profile stealth visor bar
    eye = [
        (s * 0.12, s * 0.50), (s * 0.32, s * 0.28), (s * 0.50, s * 0.24),
        (s * 0.68, s * 0.28), (s * 0.88, s * 0.50), (s * 0.68, s * 0.72),
        (s * 0.50, s * 0.76), (s * 0.32, s * 0.72),
    ]
    d.polygon(eye, outline=FG, width=int(s * 0.065))
    d.ellipse([s * 0.36, s * 0.36, s * 0.64, s * 0.64], fill=FG)
    d.ellipse([s * 0.44, s * 0.44, s * 0.56, s * 0.56], fill=DARK)
    # Concealment grass/chevron arcs underneath
    d.line([(s * 0.22, s * 0.82), (s * 0.50, s * 0.72), (s * 0.78, s * 0.82)], fill=MID, width=int(s * 0.05))


def _draw_posture_agg(d, s: int) -> None:
    # Twin forward assault spearhead chevrons (high tempo weapons-free)
    for ox, col in ((0.0, MID), (0.24, FG)):
        pts = [
            ((0.20 + ox) * s, 0.18 * s),
            ((0.56 + ox) * s, 0.50 * s),
            ((0.20 + ox) * s, 0.82 * s),
            ((0.12 + ox) * s, 0.72 * s),
            ((0.37 + ox) * s, 0.50 * s),
            ((0.12 + ox) * s, 0.28 * s),
        ]
        d.polygon(pts, fill=col)


def _draw_mortar_area(d, s: int) -> None:
    # Wide dispersion area barrage rings + 3 impact pips + descending mortar shell
    d.ellipse([s * 0.14, s * 0.46, s * 0.86, s * 0.86], outline=MID, width=int(s * 0.055))
    d.ellipse([s * 0.28, s * 0.55, s * 0.72, s * 0.77], outline=DIM, width=int(s * 0.04))
    for px, py in ((0.36, 0.66), (0.64, 0.63), (0.50, 0.71)):
        d.ellipse([(px - 0.05) * s, (py - 0.045) * s, (px + 0.05) * s, (py + 0.045) * s], fill=FG)
    # Descending shell top-left to center
    d.polygon([(s * 0.45, s * 0.14), (s * 0.55, s * 0.14), (s * 0.57, s * 0.34), (s * 0.50, s * 0.48), (s * 0.43, s * 0.34)], fill=FG)
    d.line([(s * 0.42, s * 0.15), (s * 0.58, s * 0.15)], fill=MID, width=int(s * 0.04))


def _draw_mortar_target(d, s: int) -> None:
    # Precision targeted mortar crosshair + tight central impact burst
    d.ellipse([s * 0.20, s * 0.20, s * 0.80, s * 0.80], outline=FG, width=int(s * 0.055))
    w = int(s * 0.055)
    d.line([(s * 0.50, s * 0.08), (s * 0.50, s * 0.32)], fill=FG, width=w)
    d.line([(s * 0.50, s * 0.68), (s * 0.50, s * 0.92)], fill=FG, width=w)
    d.line([(s * 0.08, s * 0.50), (s * 0.32, s * 0.50)], fill=FG, width=w)
    d.line([(s * 0.68, s * 0.50), (s * 0.92, s * 0.50)], fill=FG, width=w)
    # Tight 8-point HE star inside reticle
    pts = []
    for i in range(16):
        r = s * (0.20 if i % 2 == 0 else 0.09)
        a = i * math.pi / 8.0
        pts.append((s * 0.50 + math.cos(a) * r, s * 0.50 + math.sin(a) * r))
    d.polygon(pts, fill=MID)


def _draw_mortar_deploy(d, s: int) -> None:
    # Classic M224 60mm mortar tube + bipod legs + heavy baseplate
    # Baseplate
    d.polygon([(s * 0.18, s * 0.84), (s * 0.52, s * 0.84), (s * 0.48, s * 0.75), (s * 0.22, s * 0.75)], fill=MID)
    # Angled mortar barrel
    d.line([(s * 0.35, s * 0.76), (s * 0.72, s * 0.18)], fill=FG, width=int(s * 0.115))
    # Muzzle collar
    d.line([(s * 0.65, s * 0.16), (s * 0.78, s * 0.24)], fill=MID, width=int(s * 0.055))
    # Bipod legs
    d.line([(s * 0.56, s * 0.44), (s * 0.62, s * 0.83)], fill=MID, width=int(s * 0.055))
    d.line([(s * 0.56, s * 0.44), (s * 0.82, s * 0.83)], fill=DIM, width=int(s * 0.055))
    # Bipod yoke clamp
    d.ellipse([s * 0.49, s * 0.38, s * 0.62, s * 0.50], fill=FG)


def _draw_form_dots(d, s: int, front_pts: list[tuple[float, float]], rear_pts: list[tuple[float, float]]) -> None:
    r_f = s * 0.095
    r_r = s * 0.085
    for x, y in front_pts:
        # Tactical upward triangle / chevron for frontline infantry
        d.polygon([(x * s, (y - 0.11) * s), ((x + 0.105) * s, (y + 0.085) * s), ((x - 0.105) * s, (y + 0.085) * s)], fill=FG)
    for x, y in rear_pts:
        # Square/diamond badge for rear support asset
        d.rounded_rectangle([(x - 0.09) * s, (y - 0.09) * s, (x + 0.09) * s, (y + 0.09) * s], radius=s * 0.025, fill=MID)


def _draw_form_auto(d, s: int) -> None:
    d.polygon([(s * 0.50, s * 0.14), (s * 0.82, s * 0.50), (s * 0.50, s * 0.86), (s * 0.18, s * 0.50)], outline=FG, width=int(s * 0.065))
    d.ellipse([s * 0.39, s * 0.39, s * 0.61, s * 0.61], fill=MID)


def _draw_form_wedge(d, s: int) -> None:
    _draw_form_dots(d, s, [(0.50, 0.24), (0.24, 0.54), (0.76, 0.54)], [(0.50, 0.76)])


def _draw_form_line(d, s: int) -> None:
    _draw_form_dots(d, s, [(0.22, 0.34), (0.50, 0.34), (0.78, 0.34)], [(0.50, 0.72)])


def _draw_form_column(d, s: int) -> None:
    _draw_form_dots(d, s, [(0.50, 0.22), (0.50, 0.48)], [(0.50, 0.76)])


def _draw_form_echelon(d, s: int) -> None:
    _draw_form_dots(d, s, [(0.74, 0.24), (0.48, 0.48), (0.24, 0.72)], [(0.68, 0.72)])


def _draw_form_overwatch(d, s: int) -> None:
    _draw_form_dots(d, s, [(0.50, 0.24)], [(0.28, 0.74), (0.72, 0.74)])
    d.arc([s * 0.20, s * 0.36, s * 0.80, s * 0.84], start=210, end=330, fill=DIM, width=int(s * 0.05))


ICON_SPECS: tuple[tuple[str, Callable], ...] = (
    ("T_Cmd_Bound", _draw_bound),
    ("T_Cmd_Frag", _draw_frag),
    ("T_Cmd_Smoke", _draw_smoke),
    ("T_Cmd_Suppress", _draw_suppress),
    ("T_Cmd_AT4", _draw_at4),
    ("T_Cmd_Foxhole", _draw_foxhole),
    ("T_Cmd_Aid", _draw_aid),
    ("T_Cmd_FireManeuver", _draw_fire_maneuver),
    ("T_Cmd_Def", _draw_posture_def),
    ("T_Cmd_Tac", _draw_posture_tac),
    ("T_Cmd_Stealth", _draw_posture_stealth),
    ("T_Cmd_Agg", _draw_posture_agg),
    ("T_Cmd_MortarArea", _draw_mortar_area),
    ("T_Cmd_MortarTarget", _draw_mortar_target),
    ("T_Cmd_MortarDeploy", _draw_mortar_deploy),
    ("T_Cmd_FormAuto", _draw_form_auto),
    ("T_Cmd_FormWedge", _draw_form_wedge),
    ("T_Cmd_FormLine", _draw_form_line),
    ("T_Cmd_FormColumn", _draw_form_column),
    ("T_Cmd_FormEchelon", _draw_form_echelon),
    ("T_Cmd_FormOverwatch", _draw_form_overwatch),
)


def _render_icon(draw_fn: Callable):
    from PIL import Image, ImageDraw, ImageFilter

    big = ICON_SIZE * SS
    canvas = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    d = ImageDraw.Draw(canvas)
    draw_fn(d, big)

    # Subtle dark drop shadow behind icon silhouette so it pops against any metallic plate
    alpha = canvas.split()[3]
    shadow = Image.new("RGBA", (big, big), (4, 8, 8, 175))
    shadow_alpha = alpha.filter(ImageFilter.GaussianBlur(radius=4.5))
    shadow.putalpha(shadow_alpha)
    out = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    out.paste(shadow, (0, int(big * 0.025)), shadow)
    out = Image.alpha_composite(out, canvas)
    return out.resize((ICON_SIZE, ICON_SIZE), Image.Resampling.LANCZOS)


def generate_all(staging: Path) -> list[Path]:
    from PIL import Image, ImageDraw

    staging.mkdir(parents=True, exist_ok=True)
    generated: list[Path] = []

    # 1. Five reusable military UI plates (panel chassis + 4 button states)
    plates = {
        "T_HUD_PanelPlate": _render_plate(
            512, 256, chamfer=10,
            top_rgb=(28, 38, 35), bot_rgb=(15, 21, 20),
            border_outer=(82, 102, 95, 245),
            border_top_hl=(148, 178, 168, 190),
            border_bot_sh=(6, 10, 10, 235),
            inner_bevel=(10, 15, 14, 210),
            alpha_fill=240, rivets=True, top_ticks=True, seed=101,
        ),
        "T_HUD_ButtonNormal": _render_plate(
            256, 80, chamfer=7,
            top_rgb=(44, 56, 51), bot_rgb=(24, 32, 30),
            border_outer=(102, 122, 114, 245),
            border_top_hl=(176, 200, 190, 205),
            border_bot_sh=(7, 11, 10, 240),
            inner_bevel=(14, 20, 19, 185),
            alpha_fill=248, knurl_left=True, seed=202,
        ),
        "T_HUD_ButtonHover": _render_plate(
            256, 80, chamfer=7,
            top_rgb=(62, 82, 76), bot_rgb=(32, 46, 44),
            border_outer=(112, 224, 212, 255),
            border_top_hl=(198, 252, 244, 235),
            border_bot_sh=(10, 22, 22, 240),
            inner_bevel=(56, 164, 154, 165),
            alpha_fill=252, knurl_left=True, glow_rgb=(54, 210, 196), glow_strength=0.22, seed=303,
        ),
        "T_HUD_ButtonActive": _render_plate(
            256, 80, chamfer=7,
            top_rgb=(128, 140, 136), bot_rgb=(64, 76, 74),
            border_outer=(248, 252, 250, 255),
            border_top_hl=(255, 255, 255, 250),
            border_bot_sh=(28, 36, 36, 240),
            inner_bevel=(225, 240, 236, 180),
            alpha_fill=252, knurl_left=True, glow_rgb=(255, 255, 255), glow_strength=0.14, seed=404,
        ),
        "T_HUD_ButtonDisabled": _render_plate(
            256, 80, chamfer=7,
            top_rgb=(25, 30, 29), bot_rgb=(16, 20, 19),
            border_outer=(56, 66, 63, 215),
            border_top_hl=(78, 90, 86, 120),
            border_bot_sh=(6, 8, 8, 220),
            inner_bevel=(12, 15, 15, 165),
            alpha_fill=220, hatch_disabled=True, seed=505,
        ),
    }

    plate_imgs = {}
    for name, im in plates.items():
        p = staging / f"{name}.png"
        im.save(p)
        generated.append(p)
        plate_imgs[name] = im
        print(f"GENERATED {p.name} ({im.size[0]}x{im.size[1]})")

    # 2. All 21 crisp command/posture/mortar/formation icons
    icon_imgs = {}
    for name, fn in ICON_SPECS:
        im = _render_icon(fn)
        p = staging / f"{name}.png"
        im.save(p)
        generated.append(p)
        icon_imgs[name] = im
        print(f"GENERATED {p.name} ({im.size[0]}x{im.size[1]})")

    # 3. Contact Sheet + 1:1 Simulated Bottom HUD Preview (for single-turn visual look-dev QA!)
    sheet_w, sheet_h = 1440, 860
    sheet = Image.new("RGBA", (sheet_w, sheet_h), (24, 30, 28, 255))
    sd = ImageDraw.Draw(sheet)

    # Top row: 5 Plates
    sd.text((20, 10), "MILITARY HUD PLATES (PANEL + 4 BUTTON STATES)", fill=(168, 232, 222, 255))
    px = 20
    for pname, pw, ph in (
        ("T_HUD_PanelPlate", 280, 110),
        ("T_HUD_ButtonNormal", 240, 74),
        ("T_HUD_ButtonHover", 240, 74),
        ("T_HUD_ButtonActive", 240, 74),
        ("T_HUD_ButtonDisabled", 240, 74),
    ):
        thumb = plate_imgs[pname].resize((pw, ph), Image.Resampling.LANCZOS)
        sheet.alpha_composite(thumb, (px, 34))
        sd.text((px + 8, 34 + ph + 4), pname.replace("T_HUD_", ""), fill=(200, 214, 208, 255))
        px += pw + 20

    # Middle rows: 21 Icons at 64x64 + 24x24 gameplay scale
    sd.text((20, 174), "21 BESPOKE MILITARY COMMAND / POSTURE / MORTAR / FORMATION ICONS (64px + 24px GAMEPLAY SCALE)", fill=(168, 232, 222, 255))
    cols = 11
    for i, (iname, _) in enumerate(ICON_SPECS):
        r, c = divmod(i, cols)
        ix = 22 + c * 128
        iy = 200 + r * 116
        # Dark military tile backing
        tile = plate_imgs["T_HUD_ButtonNormal"].resize((116, 98), Image.Resampling.LANCZOS)
        sheet.alpha_composite(tile, (ix, iy))
        ic64 = icon_imgs[iname].resize((58, 58), Image.Resampling.LANCZOS)
        ic24 = icon_imgs[iname].resize((22, 22), Image.Resampling.LANCZOS)
        sheet.alpha_composite(ic64, (ix + 10, iy + 12))
        sheet.alpha_composite(ic24, (ix + 82, iy + 30))
        sd.text((ix + 6, iy + 78), iname.replace("T_Cmd_", ""), fill=(220, 232, 226, 255))

    # Bottom row: Simulated In-Game Bottom HUD Mockup (Infantry Card + Mortar Card + Task Force Card)
    sd.text((20, 444), "SIMULATED BOTTOM HUD PREVIEW (SINGLE INFANTRY  |  MORTAR SECTION  |  COMBINED TASK FORCE DELTA 4)", fill=(248, 200, 108, 255))

    def tint_plate(base_img, w, h, tint_rgb):
        import numpy as np
        arr = np.array(base_img.resize((w, h), Image.Resampling.LANCZOS), dtype=np.float32)
        for ch in range(3):
            arr[:, :, ch] = np.clip(arr[:, :, ch] * (tint_rgb[ch] / 255.0), 0, 255)
        return Image.fromarray(arr.astype(np.uint8), mode="RGBA")

    def draw_sim_btn(x, y, w, h, icon_key, label, state="normal", tint=None, key_badge=""):
        if state == "active" and tint:
            p = tint_plate(plate_imgs["T_HUD_ButtonActive"], w, h, tint)
        else:
            p = plate_imgs[{"normal": "T_HUD_ButtonNormal", "hover": "T_HUD_ButtonHover", "disabled": "T_HUD_ButtonDisabled"}[state]].resize((w, h), Image.Resampling.LANCZOS)
        sheet.alpha_composite(p, (x, y))
        ic_sz = max(16, min(h - 6, 22))
        ic = icon_imgs[icon_key].resize((ic_sz, ic_sz), Image.Resampling.LANCZOS)
        sheet.alpha_composite(ic, (x + 8, y + (h - ic_sz) // 2))
        if key_badge:
            sd.rectangle([x + w - 20, y + 3, x + w - 4, y + 14], fill=(12, 18, 18, 210), outline=(110, 138, 132, 190))
            sd.text((x + w - 16, y + 3), key_badge, fill=(170, 232, 222, 255))
        sd.text((x + 12 + ic_sz, y + (h - 11) // 2), label, fill=(238, 245, 240, 255) if state != "disabled" else (120, 135, 132, 255))

    # Mockup 1: Single Infantry Squad Card (x=20..465)
    sheet.alpha_composite(plate_imgs["T_HUD_PanelPlate"].resize((445, 240), Image.Resampling.LANCZOS), (20, 472))
    sd.text((38, 484), "POSTURE [Y]", fill=(70, 230, 216, 255))
    sd.text((254, 484), "TACTICAL ACTION [M]", fill=(250, 194, 102, 255))
    draw_sim_btn(34, 502, 50, 30, "T_Cmd_Def", "Def", "normal")
    draw_sim_btn(88, 502, 50, 30, "T_Cmd_Tac", "Tac", "active", (58, 196, 188))
    draw_sim_btn(142, 502, 50, 30, "T_Cmd_Stealth", "Stl", "normal")
    draw_sim_btn(196, 502, 50, 30, "T_Cmd_Agg", "Agg", "normal")
    draw_sim_btn(252, 502, 198, 30, "T_Cmd_FireManeuver", "FIRE & MANEUVER", "hover", key_badge="M")
    sd.text((38, 548), "ALPHA 1 / US INFANTRY", fill=(234, 244, 240, 255))
    sd.text((38, 570), "9 OK  0 WND  0 KIA | HP 125", fill=(168, 192, 190, 255))
    sd.text((38, 592), "FIREPOWER 100%", fill=(168, 192, 190, 255))
    sd.text((38, 616), "ALPHA 4    BRAVO 5", fill=(142, 168, 168, 255))
    sd.text((38, 646), "IN COVER: STONE WALL (-50%)", fill=(70, 230, 216, 255))
    draw_sim_btn(224, 550, 110, 28, "T_Cmd_Suppress", "Suppress", "normal", key_badge="C")
    draw_sim_btn(224, 582, 110, 28, "T_Cmd_Smoke", "Smoke 2", "hover", key_badge="V")
    draw_sim_btn(224, 614, 110, 28, "T_Cmd_Frag", "Frag 3", "normal", key_badge="G")
    draw_sim_btn(224, 646, 110, 28, "T_Cmd_Bound", "Bound", "active", (58, 196, 188), key_badge="B")
    draw_sim_btn(340, 582, 110, 28, "T_Cmd_Aid", "Aid", "active", (220, 148, 58), key_badge="H")
    draw_sim_btn(340, 614, 110, 28, "T_Cmd_Foxhole", "Foxhole", "normal", key_badge="K")
    draw_sim_btn(340, 646, 110, 28, "T_Cmd_AT4", "AT4 (1)", "normal", key_badge="T")

    # Mockup 2: Single Mortar Section Card (x=485..930)
    sheet.alpha_composite(plate_imgs["T_HUD_PanelPlate"].resize((445, 200), Image.Resampling.LANCZOS), (485, 512))
    sd.text((505, 526), "MORTAR 1 / M224 LIGHT MORTAR", fill=(234, 244, 240, 255))
    sd.text((505, 548), "ROUNDS 35  |  2 TUBES DEPLOYED & READY", fill=(250, 194, 102, 255))
    draw_sim_btn(502, 578, 136, 36, "T_Cmd_MortarArea", "Area Fire", "hover", key_badge="C")
    draw_sim_btn(644, 578, 136, 36, "T_Cmd_MortarTarget", "Targeted", "normal", key_badge="T")
    draw_sim_btn(786, 578, 130, 36, "T_Cmd_MortarDeploy", "Undeploy", "active", (220, 160, 62), key_badge="U")
    sd.text((505, 632), "RMB enemy: Unit Barrage | [C] Area | [T] Targeted | [U] Pack", fill=(156, 178, 176, 255))
    sd.text((505, 662), "STATUS: STANDING BY FOR CALL FOR FIRE", fill=(250, 194, 102, 255))

    # Mockup 3: Combined Task Force DELTA 4 Card (x=950..1420)
    sheet.alpha_composite(plate_imgs["T_HUD_PanelPlate"].resize((470, 240), Image.Resampling.LANCZOS), (950, 472))
    sd.text((970, 484), "TASK FORCE DELTA 4  [4]   ·   AI COHESION ON", fill=(86, 246, 224, 255))
    sd.text((970, 504), "ALPHA 1 [FRT] · MORTAR 1 [SUP] · MISSION: TAKE & HOLD 15 14", fill=(248, 200, 108, 255))
    for idx, (fk, fl, fst) in enumerate((
        ("T_Cmd_FormAuto", "Auto", "normal"), ("T_Cmd_FormWedge", "Wdg", "active"),
        ("T_Cmd_FormLine", "Line", "normal"), ("T_Cmd_FormColumn", "Col", "normal"),
        ("T_Cmd_FormEchelon", "Ech", "normal"), ("T_Cmd_FormOverwatch", "Ovw", "normal"),
    )):
        draw_sim_btn(966 + idx * 73, 526, 69, 26, fk, fl, fst, (58, 196, 188) if fst == "active" else None)
    for idx, (ik, il) in enumerate((
        ("T_Cmd_Bound", "Bnd"), ("T_Cmd_Frag", "Fr3"), ("T_Cmd_Smoke", "Sm2"),
        ("T_Cmd_Suppress", "Sup"), ("T_Cmd_AT4", "AT4"), ("T_Cmd_Tac", "Tac"),
    )):
        draw_sim_btn(966 + idx * 73, 558, 69, 30, ik, il, "hover" if idx == 2 else "normal")
    draw_sim_btn(966, 594, 144, 30, "T_Cmd_MortarArea", "Mortar Area", "normal")
    draw_sim_btn(1115, 594, 144, 30, "T_Cmd_MortarTarget", "Targeted", "normal")
    draw_sim_btn(1264, 594, 140, 30, "T_Cmd_MortarDeploy", "[U] Pack", "active", (220, 160, 62))
    sd.text((970, 642), "Voice: \"Delta 4, move / attack / sitrep\" | RMB AI Plan", fill=(156, 178, 176, 255))

    # Bottom Roster Pills mockup
    sd.text((20, 740), "BOTTOM-CENTER TASK FORCE ROSTER TABS (RADIO CHANNEL TAGS)", fill=(168, 232, 222, 255))
    draw_sim_btn(20, 766, 180, 30, "T_Cmd_FormWedge", "[4] DELTA 4 (2)", "active", (58, 196, 188))
    draw_sim_btn(210, 766, 180, 30, "T_Cmd_FormOverwatch", "[1] ECHO 1 (2)", "normal")
    draw_sim_btn(400, 766, 180, 30, "T_Cmd_FormLine", "[2] FOXTROT 2 (3)", "hover")

    preview_path = staging / "hud_theme_preview.png"
    sheet.save(preview_path)
    print(f"PREVIEW {preview_path}")
    return generated


def import_into_unreal(staging: Path) -> None:
    import unreal

    editor = unreal.EditorAssetLibrary
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    if not editor.does_directory_exist(DEST_DIR):
        editor.make_directory(DEST_DIR)

    pngs = sorted(p for p in staging.glob("T_*.png"))
    if not pngs:
        raise FileNotFoundError(f"No T_*.png textures found in {staging} — run standalone generator first")

    for png_path in pngs:
        asset_name = png_path.stem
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
            raise RuntimeError(f"Failed to import HUD theme texture {asset_name}")
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("never_stream", True)
        tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
        tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
        editor.save_loaded_asset(tex, False)
        unreal.log(f"HUD_THEME_IMPORTED {tex.get_path_name()}")


def main() -> None:
    try:
        import unreal  # noqa: F401
        root = Path(unreal.Paths.project_dir()).resolve()
        in_ue = True
    except ImportError:
        root = Path(__file__).resolve().parent.parent
        in_ue = False

    staging = root / SUB_DIR
    if in_ue:
        import_into_unreal(staging)
    else:
        generate_all(staging)


if __name__ == "__main__":
    main()
