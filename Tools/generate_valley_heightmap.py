"""Generate a 1009x1009 (1008m x 1008m, 1m/quad) eroded valley heightmap, RGBA splat masks,
and spline definitions for the UE 5.8 ModernCombatRTS NaturalValley Landscape.

Outputs to SourceAssets/Riverfront/Terrain/:
  - T_Valley_Height16.png         (final carved 16-bit PNG heightmap, 1009x1009)
  - T_Valley_Height16.r16         (final carved little-endian uint16 raw for ALandscape::Import)
  - T_Valley_BaseMacro16.r16      (pre-carve base macro heightmap for L0_BaseMacro)
  - T_Valley_RiverCarveDelta16.r16 (non-destructive river channel carve delta, uint16 centered at 32768)
  - T_Valley_RoadCarveDelta16.r16  (non-destructive road corridor delta, uint16 centered at 32768)
  - T_Valley_SplatMasks.png       (8-bit RGBA: R=flow/wet bank, G=talus/rock wear, B=moisture/grass, A=road mask)
  - valley_splines.json           (world-space cm splines for RiverSpline & RoadSpline + water surface Z)
  - valley_preview_shaded.png     (quick shaded relief preview for visual QA)

Run with:
  Intermediate\\ApacheArtPython\\Scripts\\python.exe Tools\\generate_valley_heightmap.py
"""

from __future__ import annotations

import json
import math
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
OUT_DIR = ROOT / "SourceAssets" / "Riverfront" / "Terrain"

N = 1009                # 1008m x 1008m at 1m/quad (8x8 components, 2x2 sections, 63x63 quads)
HALF_M = (N - 1) * 0.5  # 504.0 m
# UE5 Landscape Z scaling: at Landscape scale Z = 100.0, raw uint16 range [0..65535] maps to [-256m..+256m]
# (1 uint16 unit = 1/128 m = 0.78125 cm). We place valley floor around ~0..6 m (raw ~32768..33536).
Z_ZERO_U16 = 32768.0
U16_PER_M = 128.0


def smoothstep(edge0: float, edge1: float, x: np.ndarray | float) -> np.ndarray:
    t = np.clip((x - edge0) / (edge1 - edge0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def hash2d(ix: np.ndarray, iy: np.ndarray, seed: int) -> np.ndarray:
    """Crisp, artifact-free float hash without int64 multiplication overflow."""
    fx = ix.astype(np.float64) + seed * 17.13
    fy = iy.astype(np.float64) + seed * 31.71
    s = np.sin(fx * 127.1 + fy * 311.7) * 43758.5453123
    return s - np.floor(s)


def value_noise(x: np.ndarray, y: np.ndarray, seed: int) -> np.ndarray:
    ix = np.floor(x).astype(np.int64)
    iy = np.floor(y).astype(np.int64)
    fx = x - ix
    fy = y - iy
    # Quintic C2 Hermite fade eliminates all grid derivative creases on mountain slopes!
    ux = fx * fx * fx * (fx * (fx * 6.0 - 15.0) + 10.0)
    uy = fy * fy * fy * (fy * (fy * 6.0 - 15.0) + 10.0)

    a = hash2d(ix, iy, seed)
    b = hash2d(ix + 1, iy, seed)
    c = hash2d(ix, iy + 1, seed)
    d = hash2d(ix + 1, iy + 1, seed)
    return a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy


def fbm(x: np.ndarray, y: np.ndarray, octaves: int, seed: int, lacunarity: float = 2.03, gain: float = 0.5) -> np.ndarray:
    total = np.zeros_like(x, dtype=np.float64)
    amp = 1.0
    rx, ry = x.copy(), y.copy()
    norm = 0.0
    # Rotate each octave by 37.3 deg to completely eliminate cardinal grid alignment!
    c, s = math.cos(0.651), math.sin(0.651)
    for i in range(octaves):
        total += amp * (value_noise(rx, ry, seed + i * 31) * 2.0 - 1.0)
        norm += amp
        amp *= gain
        nx = (c * rx - s * ry) * lacunarity + 1.7
        ny = (s * rx + c * ry) * lacunarity - 2.3
        rx, ry = nx, ny
    return total / norm


def ridged_fbm(x: np.ndarray, y: np.ndarray, octaves: int, seed: int) -> np.ndarray:
    total = np.zeros_like(x, dtype=np.float64)
    amp = 1.0
    norm = 0.0
    weight = np.ones_like(x, dtype=np.float64)
    # Organic domain warp bends ridges into natural sweeping alpine valleys
    wx = fbm(x * 0.65 + 3.1, y * 0.65 - 1.9, octaves=2, seed=seed + 911) * 0.72
    wy = fbm(x * 0.65 - 2.4, y * 0.65 + 4.3, octaves=2, seed=seed + 977) * 0.72
    rx, ry = x + wx, y + wy
    c, s = math.cos(0.61), math.sin(0.61)
    for i in range(octaves):
        v = value_noise(rx, ry, seed + i * 57) * 2.0 - 1.0
        # Soft-abs eliminates hard mathematical creases while preserving sharp natural peaks
        n = 1.0 - np.sqrt(v * v + 0.018)
        n = np.clip(n, 0.0, 1.0)
        n = n * n * weight
        weight = np.clip(n * 1.45, 0.35, 1.0)
        total += n * amp
        norm += amp
        amp *= 0.5
        nx = (c * rx - s * ry) * 2.07 + 3.1
        ny = (s * rx + c * ry) * 2.07 - 1.4
        rx, ry = nx, ny
    return total / norm


def hydraulic_erosion(height: np.ndarray, droplets: int = 38000, seed: int = 1337) -> tuple[np.ndarray, np.ndarray]:
    """Fast particle-based hydraulic erosion producing realistic gullies & alluvial flow mask."""
    h = height.astype(np.float64).copy()
    flow = np.zeros_like(h, dtype=np.float64)
    rng = np.random.default_rng(seed)

    size = h.shape[0]
    inertia = 0.12
    sed_cap_factor = 4.2
    min_sed_cap = 0.02
    erode_speed = 0.24
    deposit_speed = 0.26
    evaporate_speed = 0.025
    gravity = 4.0
    max_steps = 44

    xs = rng.uniform(4.0, size - 5.0, droplets)
    ys = rng.uniform(4.0, size - 5.0, droplets)

    for i in range(droplets):
        px = float(xs[i])
        py = float(ys[i])
        dx = 0.0
        dy = 0.0
        speed = 1.0
        water = 1.0
        sediment = 0.0

        for _ in range(max_steps):
            ix = int(px)
            iy = int(py)
            if ix < 2 or iy < 2 or ix >= size - 3 or iy >= size - 3:
                break
            fx = px - ix
            fy = py - iy

            h00 = h[iy, ix]
            h10 = h[iy, ix + 1]
            h01 = h[iy + 1, ix]
            h11 = h[iy + 1, ix + 1]

            gx = (h10 - h00) * (1.0 - fy) + (h11 - h01) * fy
            gy = (h01 - h00) * (1.0 - fx) + (h11 - h10) * fx
            cur_h = (h00 * (1.0 - fx) + h10 * fx) * (1.0 - fy) + (h01 * (1.0 - fx) + h11 * fx) * fy

            dx = dx * inertia - gx * (1.0 - inertia)
            dy = dy * inertia - gy * (1.0 - inertia)
            dlen = math.hypot(dx, dy)
            if dlen < 1e-6:
                break
            dx /= dlen
            dy /= dlen

            nx = px + dx
            ny = py + dy
            nix = int(nx)
            niy = int(ny)
            if nix < 2 or niy < 2 or nix >= size - 3 or niy >= size - 3:
                break
            nfx = nx - nix
            nfy = ny - niy
            new_h = (
                (h[niy, nix] * (1.0 - nfx) + h[niy, nix + 1] * nfx) * (1.0 - nfy)
                + (h[niy + 1, nix] * (1.0 - nfx) + h[niy + 1, nix + 1] * nfx) * nfy
            )
            dh = new_h - cur_h
            cap = max(-dh * speed * water * sed_cap_factor, min_sed_cap)

            flow[iy, ix] += water * 0.28

            if sediment > cap or dh > 0.0:
                amt = min(dh, sediment) if dh > 0.0 else (sediment - cap) * deposit_speed
                sediment -= amt
                h[iy, ix] += amt * (1.0 - fx) * (1.0 - fy)
                h[iy, ix + 1] += amt * fx * (1.0 - fy)
                h[iy + 1, ix] += amt * (1.0 - fx) * fy
                h[iy + 1, ix + 1] += amt * fx * fy
            else:
                amt = min((cap - sediment) * erode_speed, -dh * 0.95)
                if amt > 0.0:
                    sediment += amt
                    # 3x3 weighted erosion brush keeps ridges crisp without single-pixel pitting
                    w00 = (1.0 - fx) * (1.0 - fy) * 0.55
                    w10 = fx * (1.0 - fy) * 0.55
                    w01 = (1.0 - fx) * fy * 0.55
                    w11 = fx * fy * 0.55
                    h[iy, ix] -= amt * w00
                    h[iy, ix + 1] -= amt * w10
                    h[iy + 1, ix] -= amt * w01
                    h[iy + 1, ix + 1] -= amt * w11
                    edge = amt * 0.45 * 0.25
                    h[iy - 1, ix] -= edge
                    h[iy + 1, ix] -= edge
                    h[iy, ix - 1] -= edge
                    h[iy, ix + 1] -= edge

            speed = math.sqrt(max(0.05, speed * speed + dh * gravity))
            water *= (1.0 - evaporate_speed)
            px = nx
            py = ny

    return h, flow


def river_center_y(x_m: np.ndarray | float) -> np.ndarray:
    return -38.0 + 34.0 * np.sin(x_m / 118.0 + 0.35) + 12.0 * np.cos(x_m / 56.0 - 0.5)


def river_half_width(x_m: np.ndarray | float) -> np.ndarray:
    return 11.5 + 2.8 * np.cos(x_m / 92.0 + 0.2) + 1.1 * np.sin(x_m / 44.0)


def road_center_y(x_m: np.ndarray | float) -> np.ndarray:
    # Winds cleanly across the valley opposite the river for strong RTS tactical lanes
    return 32.0 + 26.0 * np.sin(x_m / 108.0 - 0.65) + 8.5 * np.cos(x_m / 47.0 + 0.3)


def to_u16_height(h_m: np.ndarray) -> np.ndarray:
    return np.clip(np.round(Z_ZERO_U16 + h_m * U16_PER_M), 0, 65535).astype(np.uint16)


def to_u16_delta(delta_m: np.ndarray) -> np.ndarray:
    return np.clip(np.round(32768.0 + delta_m * U16_PER_M), 0, 65535).astype(np.uint16)


def main() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    coords = np.linspace(-HALF_M, HALF_M, N, dtype=np.float64)
    X, Y = np.meshgrid(coords, coords)  # X=East (cols), Y=South (rows, matches UE Landscape Y)

    # 1. Macro valley basin ringed by multi-octave ridged mountains + tactical plateaus
    dist_center_x = np.abs(X) / HALF_M
    dist_center_y = np.abs(Y) / HALF_M
    valley_mask_y = smoothstep(0.18, 0.88, np.abs(Y) / HALF_M)
    valley_mask_x = smoothstep(0.45, 0.96, np.abs(X) / HALF_M)
    rim = np.clip(np.maximum(valley_mask_y, valley_mask_x * 0.72), 0.0, 1.0)

    macro_ridge = ridged_fbm(X / 215.0 + 1.3, Y / 215.0 - 0.7, octaves=5, seed=101)
    detail_ridge = ridged_fbm(X / 88.0 - 2.1, Y / 88.0 + 1.8, octaves=4, seed=211)
    rolling = fbm(X / 96.0 + 0.4, Y / 96.0 + 0.9, octaves=4, seed=307)
    micro = fbm(X / 24.0, Y / 24.0, octaves=3, seed=419)

    # Dramatic peaks on north/south valley walls, gentler passes east/west for operational approaches
    north_peak = 42.0 * np.exp(-((X - 95.0) / 165.0) ** 2 - ((Y + 370.0) / 135.0) ** 2)
    south_peak = 48.0 * np.exp(-((X + 115.0) / 175.0) ** 2 - ((Y - 375.0) / 130.0) ** 2)
    nw_ridge = 34.0 * np.exp(-((X + 260.0) / 160.0) ** 2 - ((Y + 250.0) / 150.0) ** 2)
    se_ridge = 38.0 * np.exp(-((X - 270.0) / 155.0) ** 2 - ((Y - 260.0) / 145.0) ** 2)

    # Gentle rolling tactical knolls inside the central combat corridor
    tactical_knoll_w = 5.5 * np.exp(-((X + 105.0) / 68.0) ** 2 - ((Y + 6.0) / 38.0) ** 2)
    tactical_knoll_e = 6.2 * np.exp(-((X - 112.0) / 72.0) ** 2 - ((Y - 82.0) / 42.0) ** 2)
    tactical_plateau = 4.0 * np.exp(-((X - 18.0) / 56.0) ** 2 - ((Y - 120.0) / 36.0) ** 2)

    # Slight valley slope east->west (+1.8 m to -0.8 m) so river feels naturally graded
    valley_floor = 0.8 + rolling * 1.9 + micro * 0.28 + tactical_knoll_w + tactical_knoll_e + tactical_plateau
    mountains = rim * (32.0 * macro_ridge + 9.5 * detail_ridge + north_peak + south_peak + nw_ridge + se_ridge)
    base_macro = valley_floor + mountains

    # 2. Particle-based hydraulic erosion for realistic gullies, ridge ribs & alluvial fans
    print("Running hydraulic erosion (38,000 droplets)...")
    eroded_macro, flow_raw = hydraulic_erosion(base_macro, droplets=38000, seed=2026)

    # Subtle post-erosion Gaussian smoothing softens droplet pin-marks while preserving sharp ridges & gullies
    def blur3(arr: np.ndarray) -> np.ndarray:
        p = np.pad(arr, 1, mode="edge")
        return (
            p[1:-1, 1:-1] * 4.0
            + (p[:-2, 1:-1] + p[2:, 1:-1] + p[1:-1, :-2] + p[1:-1, 2:]) * 2.0
            + (p[:-2, :-2] + p[:-2, 2:] + p[2:, :-2] + p[2:, 2:])
        ) / 16.0

    eroded_macro = blur3(eroded_macro)
    # Subtle multi-octave high-frequency ground undulation (0.18-0.42 m rolling hummocks & micro-rills)
    # so no meadow field or valley slope ever looks like a flat plane under grazing afternoon light!
    micro_hummock = fbm(X / 22.0 + 11.3, Y / 22.0 - 7.9, octaves=4, seed=911)
    fine_ripple = fbm(X / 6.5 - 3.1, Y / 6.5 + 5.7, octaves=2, seed=977)
    eroded_macro = eroded_macro + micro_hummock * 0.42 + fine_ripple * 0.14
    # Normalize flow mask with gentle smoothing via box blur
    flow_norm = np.clip(np.log1p(flow_raw * 1.6) / np.log1p(12.0), 0.0, 1.0)
    flow_blur = (
        flow_norm
        + np.roll(flow_norm, 1, 0) + np.roll(flow_norm, -1, 0)
        + np.roll(flow_norm, 1, 1) + np.roll(flow_norm, -1, 1)
    ) / 5.0

    # 3. Non-destructive river channel carve delta (L2_HydrologyRivers)
    riv_y = river_center_y(X)
    riv_hw = river_half_width(X)
    riv_dist = np.abs(Y - riv_y)
    # Bed floor sits at fixed water_z - 2.35 m so the river surface sits cleanly ~2.35 m deep inside embankments
    WATER_LEVEL_M = -0.35
    BED_LEVEL_M = WATER_LEVEL_M - 2.35
    BANK_RIM_M = WATER_LEVEL_M + 1.35

    inner_channel = 1.0 - smoothstep(riv_hw * 0.45, riv_hw * 1.05, riv_dist)
    bank_zone = 1.0 - smoothstep(riv_hw * 0.90, riv_hw + 14.0, riv_dist)
    # Raise low spots gently into readable riverbanks, carve center cleanly down to BED_LEVEL_M
    river_target = np.where(
        inner_channel > 0.001,
        BANK_RIM_M * (1.0 - inner_channel) + BED_LEVEL_M * inner_channel,
        np.maximum(eroded_macro, WATER_LEVEL_M + 0.85),
    )
    river_blend = np.maximum(inner_channel, bank_zone * 0.72)
    after_river = eroded_macro * (1.0 - river_blend) + river_target * river_blend
    river_delta = after_river - eroded_macro

    # 4. Non-destructive unpaved valley road corridor delta (L3_RoadCorridors)
    #    Continuous, uneven compacted-dirt road: shallow depression (-0.22 m), raised shoulders (+0.13 m),
    #    broad gentle crown (+0.07 m), and subtle organic unevenness — ZERO repeating tire-rut striping!
    rd_y = road_center_y(X)
    rd_dist = np.abs(Y - rd_y)
    rd_core = 1.0 - smoothstep(2.9, 5.2, rd_dist)
    rd_shoulder = 1.0 - smoothstep(4.2, 11.5, rd_dist)
    rd_verge_berm = np.exp(-(((rd_dist - 3.65) / 0.95) ** 2))
    center_crown = np.exp(-((rd_dist / 1.35) ** 2))
    road_uneven = fbm(X / 5.5 + 3.3, Y / 5.5 - 2.1, octaves=3, seed=659)

    # Compute smooth longitudinal road profile along X by sampling along road centerline
    rd_line_samples = np.array([
        eroded_macro[int(np.clip(round((road_center_y(cx) + HALF_M)), 0, N - 1)), col]
        for col, cx in enumerate(coords)
    ])
    # Smooth longitudinal grade (box kernel width ~29 m)
    k = 15
    padded = np.pad(rd_line_samples, (k, k), mode="edge")
    rd_grade = np.convolve(padded, np.ones(2 * k + 1) / (2 * k + 1), mode="valid")
    rd_grade = np.maximum(rd_grade, WATER_LEVEL_M + 1.55)
    rd_target_grid = (
        np.broadcast_to(rd_grade[None, :], (N, N))
        - 0.22 * rd_core
        + 0.13 * rd_verge_berm
        + 0.07 * center_crown * rd_core
        + 0.032 * road_uneven * rd_core
    )
    # Flatten road core tightly, blend shoulder gently into surrounding hills
    after_road = after_river * (1.0 - rd_shoulder * 0.65 - rd_core * 0.35) + rd_target_grid * (rd_shoulder * 0.65 + rd_core * 0.35)
    # Guarantee road never dips into river channel
    road_delta = (after_road - after_river) * (1.0 - inner_channel)
    final_h = after_river + road_delta

    # 5. Compute slope & biome splat masks (RGBA)
    dy, dx = np.gradient(final_h)  # 1m spacing!
    slope_mag = np.sqrt(dx * dx + dy * dy)
    up_dot = 1.0 / np.sqrt(1.0 + slope_mag * slope_mag)

    # R: hydraulic flow / wet riverbanks (band up to +0.85 m above water level + gullies)
    wet_bank = np.clip((1.0 - smoothstep(riv_hw * 0.60, riv_hw + 6.8, riv_dist)) * (1.0 - smoothstep(WATER_LEVEL_M + 0.05, WATER_LEVEL_M + 1.85, final_h)), 0.0, 1.0)
    mask_r = np.clip(np.maximum(wet_bank, flow_blur * 0.68), 0.0, 1.0)

    # G: talus / exposed rock wear (steep slopes + high ridges + rock outcrop noise)
    steep = smoothstep(0.93, 0.72, up_dot)
    high_alt = smoothstep(13.0, 34.0, final_h)
    outcrop_n = 0.5 + 0.5 * fbm(X / 28.0 - 5.2, Y / 28.0 + 3.4, octaves=3, seed=613)
    mask_g = np.clip(steep * 0.92 + high_alt * 0.50 * (0.45 + 0.55 * detail_ridge) + (outcrop_n > 0.72) * 0.22 * (high_alt + steep), 0.0, 1.0)

    # B: soil moisture / grass suitability (organic dry-dirt & lush-grass meadow breakup!)
    valley_moist = 1.0 - smoothstep(2.0, 20.0, final_h - WATER_LEVEL_M)
    river_moist = np.exp(-((riv_dist / 85.0) ** 2)) * 0.55
    moisture_noise = 0.5 + 0.5 * fbm(X / 52.0 + 4.1, Y / 52.0 - 2.3, octaves=4, seed=709)
    patch_noise = 0.5 + 0.5 * fbm(X / 14.0 - 8.7, Y / 14.0 + 1.9, octaves=3, seed=821)
    mask_b = np.clip((valley_moist * 0.68 + river_moist * 0.45) * (0.40 + 0.72 * moisture_noise) * (0.72 + 0.35 * patch_noise) * (1.0 - steep * 0.88), 0.0, 1.0)

    # A: unpaved road corridor mask with noise-dithered feathered dirt-to-grass verges & slight dual-track wear
    edge_n = fbm(X / 7.5 + 2.1, Y / 7.5 - 4.3, octaves=3, seed=557)
    rd_edge_dist = rd_dist + edge_n * 1.15
    mask_a = np.clip(1.0 - smoothstep(2.45, 4.85, rd_edge_dist), 0.0, 1.0) * (1.0 - inner_channel)

    splat_rgba = np.stack([
        np.round(mask_r * 255.0),
        np.round(mask_g * 255.0),
        np.round(mask_b * 255.0),
        np.round(mask_a * 255.0),
    ], axis=-1).astype(np.uint8)

    # 6. Write all terrain assets
    final_u16 = to_u16_height(final_h)
    base_u16 = to_u16_height(eroded_macro)
    riv_delta_u16 = to_u16_delta(river_delta)
    rd_delta_u16 = to_u16_delta(road_delta)

    Image.fromarray(final_u16).save(OUT_DIR / "T_Valley_Height16.png")
    final_u16.astype("<u2").tofile(OUT_DIR / "T_Valley_Height16.r16")
    base_u16.astype("<u2").tofile(OUT_DIR / "T_Valley_BaseMacro16.r16")
    riv_delta_u16.astype("<u2").tofile(OUT_DIR / "T_Valley_RiverCarveDelta16.r16")
    rd_delta_u16.astype("<u2").tofile(OUT_DIR / "T_Valley_RoadCarveDelta16.r16")
    Image.fromarray(splat_rgba, mode="RGBA").save(OUT_DIR / "T_Valley_SplatMasks.png")
    # Crisp pixel-matched road micro-detail mask (R=unused/0 no rut striping, G=broad compaction gradient, B=rough verge breakup)
    crown_noise = 0.5 + 0.5 * fbm(X / 4.8 - 3.7, Y / 4.8 + 5.1, octaves=3, seed=673)
    verge_noise = np.clip(0.5 + 0.7 * fbm(X / 3.4 + 1.2, Y / 3.4 - 6.8, octaves=3, seed=719), 0.0, 1.0)
    verge_band = np.exp(-(((rd_dist - 3.35) / 1.15) ** 2))
    road_detail_r = np.zeros_like(rd_dist)
    road_detail_g = np.clip(np.exp(-((rd_dist / 1.65) ** 2)) * (0.65 + 0.35 * crown_noise) * (1.0 - inner_channel), 0.0, 1.0)
    road_detail_b = np.clip(verge_band * (0.20 + 0.80 * verge_noise) * 1.15 * (1.0 - inner_channel), 0.0, 1.0)
    road_detail_rgb = np.stack([
        np.round(road_detail_r * 255.0),
        np.round(road_detail_g * 255.0),
        np.round(road_detail_b * 255.0),
    ], axis=-1).astype(np.uint8)
    Image.fromarray(road_detail_rgb, mode="RGB").save(OUT_DIR / "T_Valley_RoadDetail.png")
    # Exact pixel-matched uint8 raw grass weightmap (1009x1009 row-major) for UE5 LandscapeGrassType baking
    rock_mask_g = np.clip(np.maximum(smoothstep(0.90, 0.72, up_dot), mask_g), 0.0, 1.0)
    road_clear_g = 1.0 - smoothstep(0.24, 0.72, mask_a - (road_detail_b - 0.30) * 0.45)
    grass_w = np.clip(
        np.power(np.clip(mask_b * 1.45, 0.0, 1.0), 0.68)
        * road_clear_g
        * (1.0 - rock_mask_g)
        * (1.0 - np.clip((mask_r - 0.35) * 1.65, 0.0, 1.0)),
        0.0,
        1.0,
    )
    grass_w = np.where(final_h < WATER_LEVEL_M + 0.25, 0.0, grass_w)
    grass_w_u8 = np.clip(np.round(grass_w * 255.0), 0, 255).astype(np.uint8)
    grass_w_u8.tofile(OUT_DIR / "T_Valley_GrassWeight8.raw")
    print(
        f"GRASS_WEIGHT_OK min={int(grass_w_u8.min())} max={int(grass_w_u8.max())} "
        f"mean={float(grass_w_u8.mean()):.1f} nonzero={int((grass_w_u8 > 0).sum())}/{grass_w_u8.size}"
    )
    # Exact pixel-matched water depth texture (0..2.5m depth -> 0..255) for artifact-free SLW river shading
    water_depth_u8 = np.clip(np.round(np.clip((WATER_LEVEL_M - final_h) / 2.5, 0.0, 1.0) * 255.0), 0, 255).astype(np.uint8)
    Image.fromarray(water_depth_u8, mode="L").save(OUT_DIR / "T_Valley_WaterDepth.png")

    # Save spline definitions (world cm, Z-up) for UE5 River/Road splines, SingleLayerWater & PCG exclusion
    spline_xs = np.linspace(-HALF_M + 8.0, HALF_M - 8.0, 48)
    river_pts = []
    road_pts = []
    for sx in spline_xs:
        ry = float(river_center_y(sx))
        hw = float(river_half_width(sx))
        river_pts.append({
            "x_cm": round(float(sx) * 100.0, 1),
            "y_cm": round(ry * 100.0, 1),
            "z_cm": round(WATER_LEVEL_M * 100.0, 1),
            "half_width_cm": round(hw * 100.0, 1),
        })
        rdy = float(road_center_y(sx))
        col = int(np.clip(round(sx + HALF_M), 0, N - 1))
        row = int(np.clip(round(rdy + HALF_M), 0, N - 1))
        road_pts.append({
            "x_cm": round(float(sx) * 100.0, 1),
            "y_cm": round(rdy * 100.0, 1),
            "z_cm": round(float(final_h[row, col]) * 100.0, 1),
            "half_width_cm": 360.0,
        })

    splines_doc = {
        "landscape_size_m": N - 1,
        "resolution": N,
        "water_level_m": WATER_LEVEL_M,
        "min_height_m": round(float(final_h.min()), 2),
        "max_height_m": round(float(final_h.max()), 2),
        "river_spline": river_pts,
        "road_spline": road_pts,
    }
    (OUT_DIR / "valley_splines.json").write_text(json.dumps(splines_doc, indent=2), encoding="utf-8")

    # Quick shaded-relief preview PNG for human/agent inspection
    light_dir = np.array([-0.55, -0.45, 0.70])
    light_dir /= np.linalg.norm(light_dir)
    nx, ny, nz = -dx, -dy, np.ones_like(final_h)
    nlen = np.sqrt(nx * nx + ny * ny + nz * nz)
    ndotl = np.clip((nx * light_dir[0] + ny * light_dir[1] + nz * light_dir[2]) / nlen, 0.12, 1.0)
    rgb = np.zeros((N, N, 3), dtype=np.float64)
    # Grass base
    rgb += np.array([0.33, 0.42, 0.24])[None, None, :] * mask_b[..., None]
    # Dry dirt base
    rgb += np.array([0.52, 0.45, 0.34])[None, None, :] * (1.0 - mask_b[..., None])
    # Rock cliffs
    rgb = rgb * (1.0 - mask_g[..., None]) + np.array([0.42, 0.40, 0.38])[None, None, :] * mask_g[..., None]
    # Road gravel
    rgb = rgb * (1.0 - mask_a[..., None]) + np.array([0.62, 0.56, 0.44])[None, None, :] * mask_a[..., None]
    # River water
    water_vis = (final_h <= WATER_LEVEL_M).astype(np.float64)
    rgb = rgb * (1.0 - water_vis[..., None]) + np.array([0.14, 0.30, 0.36])[None, None, :] * water_vis[..., None]
    rgb = np.clip(rgb * ndotl[..., None] * 1.15, 0.0, 1.0)
    Image.fromarray(np.round(rgb * 255.0).astype(np.uint8), mode="RGB").save(OUT_DIR / "valley_preview_shaded.png")

    print(f"VALLEY_HEIGHTMAP_OK N={N} min={final_h.min():.2f}m max={final_h.max():.2f}m water={WATER_LEVEL_M:.2f}m")


if __name__ == "__main__":
    main()
